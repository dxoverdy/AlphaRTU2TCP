#include "EthBridge.h"

#include <WiFi.h>
#include <driver/gpio.h>
#include <driver/spi_master.h>
#include <esp_eth.h>
#include <esp_event.h>
#include <esp_mac.h>
#include <esp_netif.h>
#include <lwip/ip.h>
#include <lwip/ip_addr.h>
#include <lwip/lwip_napt.h>
#include <dhcpserver/dhcpserver.h>
#include <dhcpserver/dhcpserver_options.h>

#include "config.h"
#include "pins.h"
#include "Log.h"
#include "Settings.h"

namespace
{
	esp_netif_t* ethNetif = nullptr;
	esp_eth_handle_t ethHandle = nullptr;
	bool isStarted = false;
	bool natEnabled = false;
	uint32_t startedAt = 0;
	uint32_t lastNatTry = 0;
	volatile bool isLinkUp = false;
	volatile uint32_t leasedIp = 0;			// network byte order, set from the event task
	volatile bool leaseChanged = false;

	uint32_t lastUplinkDns = 0;
	bool forwarding = false;			// Decided by ModbusTcp: native inverter Modbus TCP found
	bool mappedActive = false;
	uint32_t mappedUplinkIp = 0;
	uint32_t mappedClientIp = 0;

	uint32_t ip4(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
	{
		return ESP_IP4TOADDR(a, b, c, d);
	}

	void onEthEvent(void*, esp_event_base_t, int32_t id, void* data)
	{
		// Only react to our own driver instance.
		if (data == nullptr || *static_cast<esp_eth_handle_t*>(data) != ethHandle)
		{
			return;
		}
		if (id == ETHERNET_EVENT_CONNECTED)
		{
			isLinkUp = true;
			LOGF("Bridge: Ethernet link up");
		}
		else if (id == ETHERNET_EVENT_DISCONNECTED)
		{
			isLinkUp = false;
			LOGF("Bridge: Ethernet link down");
		}
	}

	void onIpAssigned(void*, esp_event_base_t, int32_t, void* data)
	{
		const auto* info = static_cast<ip_event_ap_staipassigned_t*>(data);
		if (info->esp_netif != ethNetif)
		{
			return;
		}
		leasedIp = info->ip.addr;
		leaseChanged = true;
	}

	/*
	Offer DNS to the inverter.  The DHCP server must be stopped while its options change.
	*/
	void applyDns(uint32_t dnsAddr)
	{
		esp_netif_dns_info_t dns = {};
		dns.ip.type = ESP_IPADDR_TYPE_V4;
		dns.ip.u_addr.ip4.addr = dnsAddr;
		dhcps_offer_t offerDns = OFFER_DNS;

		esp_netif_dhcps_stop(ethNetif);
		esp_netif_set_dns_info(ethNetif, ESP_NETIF_DNS_MAIN, &dns);
		esp_netif_dhcps_option(ethNetif, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &offerDns, sizeof(offerDns));
		esp_netif_dhcps_start(ethNetif);
		LOGF("Bridge: offering DNS %s", IPAddress(dnsAddr).toString().c_str());
	}

	struct PortMap
	{
		bool removeOld;
		bool addNew;
		uint32_t uplinkIp;
		uint32_t clientIp;
	};

	esp_err_t updatePortMap(void* ctx)
	{
		// Runs in the TCP/IP thread (lwIP NAT tables aren't thread safe).
		const auto* map = static_cast<PortMap*>(ctx);
		if (map->removeOld)
		{
			ip_portmap_remove(IP_PROTO_TCP, MODBUS_TCP_PORT);
		}
		if (map->addNew)
		{
			ip_portmap_add(IP_PROTO_TCP, map->uplinkIp, MODBUS_TCP_PORT, map->clientIp, MODBUS_TCP_PORT);
		}
		return ESP_OK;
	}

	bool installDriver()
	{
		// GPIO ISR service is needed for the W5500 interrupt line; fine if already installed.
		const esp_err_t isr = gpio_install_isr_service(0);
		if (isr != ESP_OK && isr != ESP_ERR_INVALID_STATE)
		{
			LOGF("Bridge: gpio_install_isr_service failed: %s", esp_err_to_name(isr));
			return false;
		}

		spi_bus_config_t bus = {};
		bus.mosi_io_num = PIN_W5500_MOSI;
		bus.miso_io_num = PIN_W5500_MISO;
		bus.sclk_io_num = PIN_W5500_SCK;
		bus.quadwp_io_num = -1;
		bus.quadhd_io_num = -1;
		esp_err_t err = spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO);
		if (err != ESP_OK)
		{
			LOGF("Bridge: SPI bus init failed: %s", esp_err_to_name(err));
			return false;
		}

		spi_device_interface_config_t dev = {};
		dev.mode = 0;
		dev.clock_speed_hz = W5500_SPI_MHZ * 1000 * 1000;
		dev.spics_io_num = PIN_W5500_CS;
		dev.queue_size = 20;

		eth_w5500_config_t w5500 = ETH_W5500_DEFAULT_CONFIG(SPI3_HOST, &dev);
		w5500.int_gpio_num = PIN_W5500_INT;

		eth_mac_config_t macConfig = ETH_MAC_DEFAULT_CONFIG();
		eth_phy_config_t phyConfig = ETH_PHY_DEFAULT_CONFIG();
		phyConfig.phy_addr = 1;
		phyConfig.reset_gpio_num = PIN_W5500_RST;

		esp_eth_mac_t* mac = esp_eth_mac_new_w5500(&w5500, &macConfig);
		esp_eth_phy_t* phy = esp_eth_phy_new_w5500(&phyConfig);
		esp_eth_config_t config = ETH_DEFAULT_CONFIG(mac, phy);
		err = esp_eth_driver_install(&config, &ethHandle);
		if (err != ESP_OK)
		{
			// Most likely no W5500 fitted or a wiring problem.
			LOGF("Bridge: W5500 not found (%s)", esp_err_to_name(err));
			ethHandle = nullptr;
			return false;
		}

		// The W5500 has no factory MAC address; use the one Espressif reserved for Ethernet.
		uint8_t macAddr[6];
		esp_read_mac(macAddr, ESP_MAC_ETH);
		esp_eth_ioctl(ethHandle, ETH_CMD_S_MAC_ADDR, macAddr);
		return true;
	}

	bool createInterface()
	{
		static esp_netif_ip_info_t ipInfo;
		ipInfo.ip.addr = ip4(BRIDGE_IP);
		ipInfo.gw.addr = ip4(BRIDGE_IP);
		ipInfo.netmask.addr = ip4(BRIDGE_NETMASK);

		static esp_netif_inherent_config_t base = {};
		base.flags = static_cast<esp_netif_flags_t>(ESP_NETIF_DHCP_SERVER | ESP_NETIF_FLAG_AUTOUP);
		base.ip_info = &ipInfo;
		base.get_ip_event = 0;		// Static address: no got/lost IP events (as for a WiFi AP)
		base.lost_ip_event = 0;
		base.if_key = "ETH_BRIDGE";
		base.if_desc = "bridge";
		base.route_prio = 5;		// Never preferred over WiFi for our own traffic

		esp_netif_config_t cfg = {};
		cfg.base = &base;
		cfg.stack = ESP_NETIF_NETSTACK_DEFAULT_ETH;

		ethNetif = esp_netif_new(&cfg);
		if (!ethNetif)
		{
			LOGF("Bridge: esp_netif_new failed");
			return false;
		}
		esp_netif_attach(ethNetif, esp_eth_new_netif_glue(ethHandle));
		return true;
	}
}

namespace bridge
{
	void begin()
	{
		if (!ENABLE_ETHERNET_BRIDGE || !settings::get().ethernet)
		{
			return;
		}
		// Arduino's Network layer has already created the TCP/IP stack and default event loop
		// (WiFi starts before us), so esp_netif_init() isn't repeated here.
		if (!installDriver() || !createInterface())
		{
			return;
		}

		esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, onEthEvent, nullptr);
		esp_event_handler_register(IP_EVENT, IP_EVENT_AP_STAIPASSIGNED, onIpAssigned, nullptr);

		const esp_err_t err = esp_eth_start(ethHandle);
		if (err != ESP_OK)
		{
			LOGF("Bridge: esp_eth_start failed: %s", esp_err_to_name(err));
			return;
		}

		// NAT is switched on from loop(): esp_eth_start() only queues the start, and ESP-IDF refuses
		// NAT until the interface is up, which happens shortly afterwards on the event task.
		applyDns(ip4(BRIDGE_FALLBACK_DNS));
		isStarted = true;
		startedAt = millis();
		LOGF("Bridge: started on %s", IPAddress(ip4(BRIDGE_IP)).toString().c_str());
	}

	void loop()
	{
		if (!isStarted)
		{
			return;
		}

		// Translate everything arriving on this interface out through WiFi - unless the cloud
		// setting is off, in which case the inverter gets an address but no way out.
		const bool wantNat = settings::get().cloud;
		if (natEnabled && !wantNat)
		{
			esp_netif_napt_disable(ethNetif);
			natEnabled = false;
			LOGF("Bridge: NAT off (cloud setting off) - inverter has LAN only");
		}
		if (!natEnabled && wantNat && millis() - lastNatTry >= 1000)
		{
			lastNatTry = millis();
			if (esp_netif_napt_enable(ethNetif) == ESP_OK)
			{
				natEnabled = true;
				LOGF("Bridge: NAT on");
			}
			else if (lastNatTry - startedAt >= 10000 && lastNatTry - startedAt < 11000)
			{
				LOGF("Bridge: NAT still failing to start - retrying");
			}
		}

		if (leaseChanged)
		{
			leaseChanged = false;
			LOGF("Bridge: inverter given %s", IPAddress(leasedIp).toString().c_str());
		}

		const bool uplink = WiFi.status() == WL_CONNECTED;
		const uint32_t uplinkIp = uplink ? static_cast<uint32_t>(WiFi.localIP()) : 0;

		// Pass on the router's DNS server once we know it.
		const uint32_t configuredDns = ip4(BRIDGE_DNS);
		const uint32_t wantedDns = configuredDns ? configuredDns
								 : (uplink && static_cast<uint32_t>(WiFi.dnsIP(0)) ? static_cast<uint32_t>(WiFi.dnsIP(0)) : ip4(BRIDGE_FALLBACK_DNS));
		if (wantedDns != lastUplinkDns)
		{
			lastUplinkDns = wantedDns;
			applyDns(wantedDns);
		}

		// Keep the Modbus TCP port forward (if wanted) pointing at the current addresses.
		const bool wantMap = forwarding && uplinkIp && leasedIp;
		if (wantMap != mappedActive || (wantMap && (uplinkIp != mappedUplinkIp || leasedIp != mappedClientIp)))
		{
			PortMap map{ mappedActive, wantMap, uplinkIp, leasedIp };
			esp_netif_tcpip_exec(updatePortMap, &map);
			mappedActive = wantMap;
			mappedUplinkIp = uplinkIp;
			mappedClientIp = leasedIp;
			if (wantMap)
			{
				LOGF("Bridge: forwarding %s:%u to inverter %s:%u", IPAddress(uplinkIp).toString().c_str(), MODBUS_TCP_PORT,
					 IPAddress(leasedIp).toString().c_str(), MODBUS_TCP_PORT);
			}
		}
	}

	void setForwarding(bool enable) { forwarding = enable; }
	bool started() { return isStarted; }
	bool linkUp() { return isLinkUp; }
	IPAddress clientIp() { return IPAddress(leasedIp); }
}

/*
EthBridge.h - W5500 Ethernet port facing the inverter, routed (NAT) out over WiFi.

	Home WiFi  <--  ESP32 (WiFi station, NAT)  <--  W5500  <--  AlphaESS LAN port
	                 192.168.50.1 on the Ethernet side; the inverter gets 192.168.50.2+ by DHCP

The inverter's cloud traffic is translated out through our WiFi address, so it keeps
reporting to AlphaESS.  If the inverter has its own Modbus TCP server, port 502 on our
WiFi address is forwarded to it (decided by ModbusTcp.cpp).

This is built directly on ESP-IDF rather than the Arduino ETH class, because ETH always creates
the interface as a DHCP client and we need it to be the DHCP server.
*/
#pragma once

#include <Arduino.h>
#include <IPAddress.h>

namespace bridge
{
	void begin();
	void loop();

	bool started();			// W5500 found and interface up
	bool linkUp();			// Cable connected to something that's powered
	IPAddress clientIp();	// Address handed to the inverter, 0.0.0.0 until it asks

	// Forward MODBUS_TCP_PORT on the WiFi address to the inverter (native Modbus TCP).
	void setForwarding(bool enable);	// Port 502 NAT forward - unused: AlphaRTU2TCP relays instead (ModbusTcp.h)
}

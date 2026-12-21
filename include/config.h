/*
config.h - user-tunable settings for AlphaRTU2TCP.

Credentials live in secrets.h (copy secrets.h.example).  GPIOs live in pins.h.
*/
#pragma once

#include <stdint.h>

// Firmware version, shown on the display and in the boot log.
#define FW_VERSION "v1.0.0"

// Default device name: hostname and mDNS name (<name>.local) for OTA and the web panel.  It can be
// changed on the panel (WiFi -> Name) or the web panel; WiFi -> Clear puts it back to this.
#define DEVICE_NAME "AlphaRTU2TCP"

// Product name in the log banner (NetLog.cpp, shared with SofarRTU2TCP).
#define PRODUCT_NAME "AlphaRTU2TCP"

// ---------------------------------------------------------------------------------------------
// Inverter (RS485 / Modbus RTU)
// ---------------------------------------------------------------------------------------------

// Modbus slave address. 0x55 (85) is the AlphaESS default.
#define ALPHA_SLAVE_ID 0x55

// Fixed baud rate, or 0 to try the common rates on boot until the inverter answers.
// Known defaults: SMILE5 / SMILE-B3 / SMILE-T10 9600, Storion T30 19200.  The search order is
// 9600, 115200, 256000 (the three the inverter's 0x0810 offers), then 19200 ... 4800.  After changing
// the inverter's own Modbus settings, restart AlphaRTU2TCP so it searches again.
constexpr uint32_t ALPHA_BAUD_RATE = 0;

// Minimum gap between Modbus commands - the starting value only: the gap actually used follows the
// inverter model (AlphaRTU2TCP -> Multipliers -> Command gap): SMILE-B3 none (tested), SMILE 5 300ms.
// AlphaESS's V1.23 register document asks for more than 300ms ("Befehlsintervall > 300 ms").
constexpr uint32_t RS485_MIN_COMMAND_INTERVAL_MS = 0;

// How long to wait for each byte of a reply.  AlphaESS: response time < 300ms.
constexpr uint32_t RS485_BYTE_TIMEOUT_MS = 400;
// Try again this many times when the inverter doesn't reply (or the reply is garbled), before a
// Modbus TCP client or the panel is told it failed.  Overnight on a SMILE-B3, about 1 in 1,300
// requests went unanswered and the next one worked.  Modbus exceptions are never retried.
constexpr uint8_t RS485_RETRIES = 1;
// Circuit breaker: after this many failed requests in a row, stop asking the inverter for
// RS485_PAUSE_MS (requests fail at once), then try one.  Everything runs in one loop, so without
// this a silent inverter holds every client and the front panel up for ~1s per request.
constexpr uint8_t RS485_FAILURES_BEFORE_PAUSE = 3;
constexpr uint32_t RS485_PAUSE_MS = 5000;

// Register values are reused for this long, shared by the front panel and every Modbus TCP
// client, so the RS485 link isn't asked the same thing repeatedly.  AlphaESS's own systems
// refresh at most every 10 seconds.  0 = no caching.
constexpr uint32_t REGISTER_CACHE_SECONDS = 10;

// ---------------------------------------------------------------------------------------------
// Ethernet bridge (W5500)
// ---------------------------------------------------------------------------------------------
// The W5500 faces the inverter's LAN port.  AlphaRTU2TCP acts as a small router: it hands the
// inverter an address on a private subnet by DHCP and NATs its traffic out over WiFi, so the
// inverter keeps reaching the AlphaESS cloud without a cable back to the house.
// Set false if you have no W5500 - everything else works without it.
constexpr bool ENABLE_ETHERNET_BRIDGE = true;
// Private subnet on the inverter side.  Must not overlap your home network.
#define BRIDGE_IP       192, 168, 50, 1
#define BRIDGE_NETMASK  255, 255, 255, 0
// DNS offered to the inverter.  0,0,0,0 = pass on whatever DNS server your router gave us.
#define BRIDGE_DNS      0, 0, 0, 0
#define BRIDGE_FALLBACK_DNS 1, 1, 1, 1
// SPI clock for the W5500.  Lower it if you see Ethernet errors with long wires on a protoboard.
constexpr uint8_t W5500_SPI_MHZ = 16;

// ---------------------------------------------------------------------------------------------
// Modbus TCP on port 502 of AlphaRTU2TCP's WiFi address
// ---------------------------------------------------------------------------------------------
//   automatic    Serve Modbus TCP ourselves (translated to RS485) from boot.  Whenever the inverter
//                gets an Ethernet address, check whether it has its own Modbus TCP server; if it
//                does, relay requests to it (and fall back to RS485 if that stops working).
//   gatewayOnly  Always translate to RS485 (never relay).
//   forwardOnly  Always relay to the inverter's own server (needs the Ethernet bridge).
//   off          Nothing on port 502.
enum class ModbusTcpMode { automatic, gatewayOnly, forwardOnly, off };
constexpr ModbusTcpMode MODBUS_TCP_MODE = ModbusTcpMode::automatic;
constexpr uint16_t MODBUS_TCP_PORT = 502;
// Port of the inverter's own Modbus TCP server, when relaying to it.
constexpr uint16_t MODBUS_TCP_RELAY_PORT = 502;
// Anything on your network can use port 502.  Writes (functions 6 and 16) change inverter
// settings - set false to make the gateway read-only.
constexpr bool MODBUS_TCP_ALLOW_WRITES = true;
constexpr uint8_t MODBUS_TCP_MAX_CLIENTS = 4;

// ---------------------------------------------------------------------------------------------
// Front panel
// ---------------------------------------------------------------------------------------------
constexpr bool ENABLE_BUTTONS = true;
// Upper limit for any charge/discharge power (protocol maximum 32000).  The everyday maximum
// is a setting in the on-screen menu, stored in flash.
constexpr uint32_t ABSOLUTE_MAX_WATTS = 32000;

// End a force charge/discharge once the inverter has reached the target.  The inverter stops the
// battery at the target SOC but keeps dispatch on until its timer runs out, holding the battery
// idle meanwhile (tested on a SMILE-B3).  So: if a charge or discharge dispatch - from the panel or
// any Modbus TCP client - has left the battery idle (|power| below the threshold) for this long,
// write dispatch off.  "Hold" is meant to be idle and is left alone.
constexpr bool DISPATCH_AUTO_STOP = true;
constexpr int32_t DISPATCH_IDLE_WATTS = 100;
constexpr uint32_t DISPATCH_IDLE_STOP_SECONDS = 60;

// ---------------------------------------------------------------------------------------------
// Resilience
// ---------------------------------------------------------------------------------------------

// Restart the device every N hours, or 0 to never.  Uses 64-bit uptime so any value works.
constexpr uint32_t FORCE_RESTART_HOURS = 0;

// Restart if WiFi has been down this long (0 = never).  Reconnection is otherwise automatic.
constexpr uint32_t WIFI_DOWN_RESTART_MINUTES = 30;

// If the firmware crashes this many times in a row shortly after boot, start in safe mode:
// WiFi + OTA only, so a bad build can be replaced without a USB cable.
constexpr uint8_t SAFE_MODE_CRASH_THRESHOLD = 3;
// Uptime after which a boot is considered good and the crash counter is cleared.
constexpr uint32_t SAFE_MODE_STABLE_SECONDS = 60;

// ---------------------------------------------------------------------------------------------
// Inverter clock (src/ClockSync.h).  How often to sync is a menu setting (default every 24h).
// ---------------------------------------------------------------------------------------------
// The time zone the inverter's clock starts in, until one is chosen on the panel (Clock -> Time
// zone) or the web API: a name from src/TimeZones.cpp, e.g. "Europe/London" (GMT/BST).  The
// inverter shows local time, as AlphaESS's cloud sets it.  Off-peak tariffs that run on GMT all
// year (Economy 7) then need their charge times moving by an hour twice a year.
#define CLOCK_TIMEZONE "UTC"
#define CLOCK_NTP_SERVER_1 "pool.ntp.org"
#define CLOCK_NTP_SERVER_2 "time.cloudflare.com"
// Only write the clock if it is at least this far out (seconds).
constexpr uint32_t CLOCK_SYNC_MIN_DRIFT_SECONDS = 2;

// ---------------------------------------------------------------------------------------------
// Diagnostics (serial output at 115200 baud, and over the network - see src/NetLog.h)
// ---------------------------------------------------------------------------------------------
// Log readable over WiFi: nc <DEVICE_NAME>.local 23.  Read-only.  The history (start-up messages
// included) is sent first when you connect.
constexpr bool ENABLE_NETWORK_LOG = true;
constexpr uint16_t NETWORK_LOG_PORT = 23;
constexpr size_t NETWORK_LOG_HISTORY_BYTES = 4096;

#define RTU_DEBUG                 // General progress and errors
//#define RTU_DEBUG_LEVEL2        // Verbose tracing
//#define RTU_DEBUG_TX_RX         // Hex dump of every Modbus RTU frame sent and received

// ---------------------------------------------------------------------------------------------
// Web panel (src/WebPanel.h): http://<DEVICE_NAME>.local/ - the live screen with its buttons, plus
// a small JSON API for settings and status.  Login: user WEB_USER, password OTA_PASSWORD from
// secrets.h (define WEB_PASSWORD there to use a different one).  Plain HTTP: home network only.
// ---------------------------------------------------------------------------------------------
constexpr bool ENABLE_WEB_PANEL = true;
constexpr uint16_t WEB_PORT = 80;
#define WEB_USER "admin"

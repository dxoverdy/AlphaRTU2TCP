/*
Settings.h - user preferences stored in the ESP32's flash (NVS), edited from the front panel.
*/
#pragma once

#include <Arduino.h>
#include "config.h"
#include "TimeZones.h"
#include "Scaling.h"

struct Settings
{
	uint16_t chargeWatts = 3000;
	uint16_t chargeMinutes = 120;		// Duration, 1 .. 23h59m
	uint8_t chargeSoc = 100;			// Charge until this SOC
	uint16_t dischargeWatts = 3000;
	uint16_t dischargeMinutes = 120;
	uint8_t dischargeSoc = 10;			// Discharge until this SOC
	uint16_t modeWatts = 3000;			// Power last used for the other dispatch modes
	uint16_t modeMinutes = 60;			// Time last used for the other dispatch modes
	uint16_t screenTimeoutSeconds = 120;	// 0 = never sleep
	uint8_t clockSyncHours = 0;			// Set the inverter's clock from internet time every N hours; 0 = off.
										// Off until chosen: an unconfigured box mustn't write UTC into a local-time inverter
	char timeZone[timezones::NAME_SIZE] = CLOCK_TIMEZONE;	// A name from TimeZones.cpp
	uint8_t inverterModel = scaling::MODEL_SMILE_B3;	// scaling::Model - picks the register multipliers
	uint8_t scales[scaling::REG_COUNT] = {};	// Multiplier (index into scaling::FACTOR_TEXTS) per register, for Other
	uint8_t commandGap = 0;					// RS485 command gap (index into scaling::GAP_CHOICES), for Other

	// WiFi, set from the panel or web panel (Net.cpp).  An empty SSID means the network built in
	// from secrets.h.  Only written once a new network has been joined successfully.
	char deviceName[32] = DEVICE_NAME;	// Hostname / mDNS name / OTA name
	char wifiSsid[33] = "";
	char wifiPassword[65] = "";

	// Connections (defaults from config.h).  Ethernet and Modbus TCP mode apply after a restart;
	// cloud and writes apply straight away.
	bool ethernet = ENABLE_ETHERNET_BRIDGE;		// Run the W5500 bridge at all
	bool cloud = true;							// Let the inverter out to the internet (NAT)
	uint8_t modbusTcpMode = static_cast<uint8_t>(MODBUS_TCP_MODE);	// ModbusTcpMode
	bool modbusTcpWrites = MODBUS_TCP_ALLOW_WRITES;
};

namespace settings
{
	constexpr uint16_t MIN_WATTS = 1;
	constexpr uint16_t MAX_DURATION_MINUTES = 23 * 60 + 59;

	void begin();
	Settings& get();
	void save();		// Validates, then writes anything that changed
	bool validDeviceName(const char* name);	// Usable as a hostname
}

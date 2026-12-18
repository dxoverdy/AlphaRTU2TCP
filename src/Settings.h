/*
Settings.h - user preferences stored in the ESP32's flash (NVS), edited from the front panel.
*/
#pragma once

#include <Arduino.h>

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
	uint8_t clockSyncHours = 24;		// Set the inverter's clock from internet time every N hours; 0 = off
};

namespace settings
{
	constexpr uint16_t MIN_WATTS = 1;
	constexpr uint16_t MAX_DURATION_MINUTES = 23 * 60 + 59;

	void begin();
	Settings& get();
	void save();		// Validates, then writes anything that changed
}

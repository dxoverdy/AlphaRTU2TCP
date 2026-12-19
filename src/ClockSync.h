/*
ClockSync.h - keep the inverter's clock right, from internet time.

The EMS's clock drifts (4 minutes in a few days on a SMILE-B3), and its charge/discharge time
periods run on it - so a slow clock can mean minutes of grid charging at the day rate.  The ESP32
gets the time from NTP servers (CLOCK_NTP_SERVER_1/2) and writes it to the inverter's clock
registers 0x0740-0x0742 every few hours (a setting: Off / 1 / 6 / 12 / 24h), only if it has drifted
by CLOCK_SYNC_MIN_DRIFT_SECONDS or more.  The inverter keeps local time in the chosen time zone
(a setting, names from TimeZones.cpp; CLOCK_TIMEZONE until one is chosen) - the same as AlphaESS's
cloud sets it, so the two don't fight.  When daylight saving starts or ends the clock is checked
straight away.  Time-of-use periods are NOT moved: an off-peak tariff on GMT all year needs its
charge times moving by hand twice a year.

Register layout, one byte each, high byte first: 0x0740 = YY MM, 0x0741 = DD HH, 0x0742 = mm ss.
The three must be read together - read one at a time they return 0.
*/
#pragma once

#include <Arduino.h>
#include <time.h>

namespace clocksync
{
	struct Reading
	{
		bool inverterOk = false;	// Inverter clock read
		bool internetOk = false;	// NTP time known
		time_t inverter = 0;		// Inverter clock, read as local time in the chosen time zone
		time_t internet = 0;
		int32_t offsetSeconds = 0;	// inverter - internet (negative = inverter slow)
	};

	void begin();		// After WiFi has started
	void loop();
	void applyTimeZone();	// After the time zone setting changes: use it, and check the inverter soon

	Reading read();					// Reads the inverter clock now (no cache) and compares
	bool syncNow(Reading& after);	// Writes internet time to the inverter, then reads it back

	bool internetTimeKnown();
	uint32_t lastSyncAgeSeconds();	// UINT32_MAX if never synced since start
	int32_t lastCorrectionSeconds();	// The offset found before the last sync
}

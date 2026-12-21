/*
Inverter.h - finds the inverter on RS485 and keeps a snapshot of headline values for the panel.

On boot the baud rate is found by trying common rates every 2 seconds (or the fixed
ALPHA_BAUD_RATE).  Snapshot reads go through AlphaBus, so they share its cache with Modbus TCP
clients.
*/
#pragma once

#include <Arduino.h>

namespace inverter
{
	enum class Mode { unknown, normal, charging, discharging, holding, dispatchOther };

	struct Snapshot
	{
		bool valid = false;
		uint32_t takenAt = 0;		// millis()
		Mode mode = Mode::unknown;
		uint16_t socTenths = 0;		// 645 = 64.5%
		int32_t batteryWatts = 0;	// + discharging, - charging
		int32_t gridWatts = 0;		// + importing, - exporting
		int32_t solarWatts = 0;		// PV meter + all PV strings
		int32_t loadWatts = 0;		// Derived: grid + inverter AC + PV meter (see docs/smile-b3-survey.md)
	};

	void begin();
	void loop();

	bool online();
	const char* serialNumber();		// Empty until known
	const char* statusText();		// What the link is doing / last error, for the display
	const Snapshot& snapshot();
	const char* modeName(Mode mode);
	void refreshSoon();				// Refresh the snapshot on the next loop (after a dispatch change)
	void flashLed();
}

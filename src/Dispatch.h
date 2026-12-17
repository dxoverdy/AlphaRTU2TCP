/*
Dispatch.h - force charge / force discharge / return to normal, from the front panel.
*/
#pragma once

#include <Arduino.h>

namespace dispatch
{
	enum class Mode { charge, discharge };

	struct Result
	{
		bool ok = false;
		const char* reason = "";	// e.g. "NO-RSP" when it failed
	};

	// watts: 1 .. Max power setting, socPercent: stop at this SOC, seconds: > 0
	Result start(Mode mode, uint32_t watts, uint8_t socPercent, uint32_t seconds);
	Result stop();

	// Any dispatch mode (AlphaESS mode numbers 1-7, 19).  signedWatts: + toward discharge / - toward
	// charge, written with the 32000 offset; 0 for modes that take no power.  socPercent 0 for
	// modes without a target.  The whole block is one write, as for start().
	Result startMode(uint16_t mode, int32_t signedWatts, uint8_t socPercent, uint32_t seconds);
}

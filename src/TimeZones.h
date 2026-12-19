/*
TimeZones.h - the time zones offered for the inverter's clock.

The ESP32 has no time-zone database, so each zone carries its POSIX TZ rule (offset and
daylight-saving dates).  Names follow the IANA database ("Europe/London"), a few shortened to fit
the 21-character screen.  Settings store the name, so the list can be reordered or extended freely.
*/
#pragma once

#include <stddef.h>

namespace timezones
{
	constexpr size_t NAME_SIZE = 24;	// Longest name + terminator

	size_t count();
	const char* name(size_t index);
	const char* posix(size_t index);
	int find(const char* name);		// Index, or -1 if unknown
	const char* posixFor(const char* name);	// The rule for a name; UTC if unknown
}

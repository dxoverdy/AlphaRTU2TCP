/*
AlphaText.h - AlphaESS status, fault, warning and grid-code register values as short texts for
the front panel (128x64 OLED, 21 characters a line).  Every text is a static string in flash.
*/
#pragma once

#include <stdint.h>
#include <stddef.h>

namespace alphatext
{
	// Grid regulation / safety standard, register 0x1000.
	const char* gridCodeName(uint16_t code);		// short name, e.g. "G99"; nullptr if unknown
	size_t gridCodeCount();							// number of known codes
	uint16_t gridCodeAt(size_t index);				// display order (UK/IE first, then A-Z); 0xFFFF past the end
	const char* gridCodeDescription(uint16_t code);	// up to ~40 chars, e.g. "UK >16A per phase", or "" if none

	// Enum registers.  "Unknown" (never nullptr) for values with no text.
	const char* batteryStatus(uint16_t value);		// 0x0103
	const char* batteryRelayStatus(uint16_t value);	// 0x0104
	const char* batteryType(uint16_t value);		// 0x011A, e.g. 24 -> "M4856-P"
	const char* inverterWorkMode(uint16_t value);	// 0x0440
	const char* dispatchModeName(uint16_t mode);	// 0x0885: 1..10, 19..25, e.g. 3 -> "Load following"

	// Bit fields: write up to maxOut pointers to static strings, one per set bit that has a meaning
	// (lowest bit first; for two-word registers word 1 then word 2), and return how many were written.
	// Set bits with no text go into the unknown mask(s) - show those as "Bit N".  out may be nullptr
	// when maxOut is 0; the unknown pointers may be nullptr if not wanted.
	size_t systemFaults(uint32_t bits, const char** out, size_t maxOut, uint32_t* unknownBits);		// 0x08D4-0x08D5
	size_t inverterWarnings(uint32_t w1, uint32_t w2, const char** out, size_t maxOut, uint32_t* unknown1, uint32_t* unknown2);	// 0x0436-0x0439
	size_t inverterFaults(uint32_t f1, uint32_t f2, const char** out, size_t maxOut, uint32_t* unknown1, uint32_t* unknown2);	// 0x043A-0x043D
	size_t batteryFaults(uint32_t bits, const char** out, size_t maxOut, uint32_t* unknownBits);	// 0x011E-0x011F
	size_t batteryWarnings(uint32_t bits, const char** out, size_t maxOut, uint32_t* unknownBits);	// 0x011C-0x011D
}

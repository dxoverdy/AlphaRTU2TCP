/*
Alpha.h - the few AlphaESS registers AlphaRTU2TCP itself uses (front panel and dispatch).

Everything else is left to whatever talks to the Modbus TCP gateway.  Addresses and scaling are
from AlphaESS's "Modbus RTU" register list V1.23 and dispatch guide V1.0 (2022-11-11).
*/
#pragma once

#include <stdint.h>

namespace alpha
{
	// Grid meter / PV meter
	constexpr uint16_t GRID_TOTAL_ACTIVE_POWER = 0x0021;	// int32, W, + import / - export
	constexpr uint16_t PV_METER_TOTAL_ACTIVE_POWER = 0x00A1;	// int32, W

	// Battery
	constexpr uint16_t BATTERY_SOC = 0x0102;				// uint16, 0.1%
	constexpr uint16_t BATTERY_POWER = 0x0126;				// int16, W, + discharge / - charge

	// Inverter AC power (house side), + to the house / - charging from it.  Listed as int32, but a
	// SMILE-B3 puts a signed 16-bit value in the low register and leaves the high one at 0000.
	constexpr uint16_t INVERTER_POWER_TOTAL = 0x040C;

	// Inverter PV strings: PV1..PV6 power (int32 W) at 0x041F + 4n, within 0x041F-0x0434
	constexpr uint16_t PV_BLOCK_START = 0x041F;
	constexpr uint16_t PV_BLOCK_COUNT = 22;
	constexpr uint16_t PV_STRING_COUNT = 6;
	constexpr uint16_t PV_STRING_STRIDE = 4;

	// System
	constexpr uint16_t EMS_SERIAL_NUMBER = 0x0743;			// 8 registers, ASCII
	constexpr uint16_t EMS_SERIAL_NUMBER_COUNT = 8;
	constexpr uint16_t GRID_REGULATION = 0x1000;			// Present on every model: used to find the baud rate

	// Dispatch block (write all nine in one function 0x10 request)
	constexpr uint16_t DISPATCH_START = 0x0880;				// 1 on / 0 off
	constexpr uint16_t DISPATCH_ACTIVE_POWER = 0x0881;		// int32, 32000 offset
	constexpr uint16_t DISPATCH_MODE = 0x0885;
	constexpr uint16_t DISPATCH_BLOCK_COUNT = 9;
	constexpr uint16_t DISPATCH_MODE_SOC_CONTROL = 2;
	constexpr int32_t DISPATCH_POWER_OFFSET = 32000;
	// Reactive power uses the same 32000 offset, so 32000 = none.  The guide's text and example say
	// "0", but its own register table says "Offset: 32000", and the inverter resets the block to
	// 32000 itself when a dispatch ends.  A SMILE-B3 ignores the value either way (tested 2026-12-16).
	constexpr uint32_t DISPATCH_REACTIVE_NEUTRAL = 32000;
	// Dispatch SOC 0x0886 is 0.4%/bit (one SMILE-B3 test stopped nearer 0.38, with a lagging SOC
	// register; a 100% target is untested): the multiplier is in Scaling.cpp.
}

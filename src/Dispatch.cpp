/*
Dispatch.cpp - AlphaESS dispatch, as defined in their Modbus/Server API Guide (dispatch,
V1.0 EN, 2022-11-11): nine registers from 0x0880 written in one function 0x10 request.

	0x0880       Status          1 = on, 0 = off
	0x0881-0882  Active power    32000 offset (32 bit): below charges, above discharges
	0x0883-0884  Reactive power  32000 offset (32 bit): 32000 = none (see Alpha.h)
	0x0885       Mode            2 = state of charge control
	0x0886       SOC to stop     SOC / 0.4 (250 = 100%)
	0x0887-0888  Time            seconds (32 bit)
*/
#include "Dispatch.h"

#include "Alpha.h"
#include "AlphaBus.h"
#include "Inverter.h"
#include "Log.h"
#include "Scaling.h"

namespace
{
	dispatch::Result finish(ModbusResult r)
	{
		dispatch::Result result;
		result.ok = r == ModbusResult::ok;
		result.reason = modbusResultShort(r);
		if (!result.ok)
		{
			LOGF("Dispatch write failed: %s", modbusResultName(r));
		}
		inverter::refreshSoon();
		return result;
	}
}

namespace dispatch
{
	Result start(Mode mode, uint32_t watts, uint8_t socPercent, uint32_t seconds)
	{
		LOGF("%s: %lu W until %u%% SOC for %lu s", mode == Mode::charge ? "Charge" : "Discharge",
			 static_cast<unsigned long>(watts), socPercent, static_cast<unsigned long>(seconds));
		const int32_t signedWatts = mode == Mode::charge ? -static_cast<int32_t>(watts) : static_cast<int32_t>(watts);
		return startMode(alpha::DISPATCH_MODE_SOC_CONTROL, signedWatts, socPercent, seconds);
	}

	Result startMode(uint16_t mode, int32_t signedWatts, uint8_t socPercent, uint32_t seconds)
	{
		const uint32_t power = static_cast<uint32_t>(alpha::DISPATCH_POWER_OFFSET + signedWatts);
		const float perBit = scaling::factor(scaling::DISPATCH_SOC);
		uint32_t soc = static_cast<uint32_t>(socPercent / perBit + 0.5f);
		const uint32_t full = static_cast<uint32_t>(100.0f / perBit + 0.5f);	// 250 at 0.4%/bit
		if (soc > full) soc = full;
		if (mode != alpha::DISPATCH_MODE_SOC_CONTROL)
		{
			LOGF("Dispatch mode %u: %+ld W for %lu s", mode, static_cast<long>(signedWatts), static_cast<unsigned long>(seconds));
		}

		const uint16_t block[alpha::DISPATCH_BLOCK_COUNT] = {
			1,										// status: on
			static_cast<uint16_t>(power >> 16),		// active power
			static_cast<uint16_t>(power & 0xFFFF),
			static_cast<uint16_t>(alpha::DISPATCH_REACTIVE_NEUTRAL >> 16),	// reactive power: none
			static_cast<uint16_t>(alpha::DISPATCH_REACTIVE_NEUTRAL & 0xFFFF),
			mode,									// mode
			static_cast<uint16_t>(soc),				// SOC to stop
			static_cast<uint16_t>(seconds >> 16),	// time
			static_cast<uint16_t>(seconds & 0xFFFF),
		};
		return finish(bus::writeMultiple(alpha::DISPATCH_START, block, alpha::DISPATCH_BLOCK_COUNT));
	}

	// One register is enough: a SMILE-B3 then parks the rest of the block itself (tested 2026-12-21:
	// 0x0880 = 0 at 20s into a 60s charge, block back to 0,0,32000,0,32000,0,0,0,0 and the battery idle
	// within 11s).  Then check it took - read 0x0880 again 2s later before calling it a failure.
	Result stop()
	{
		const uint16_t off[] = { 0 };
		Result result = finish(bus::writeMultiple(alpha::DISPATCH_START, off, 1));
		if (!result.ok) return result;
		bool readOk = false;
		for (uint8_t attempt = 0; attempt < 2; attempt++)
		{
			if (attempt) delay(2000);
			uint16_t status = 0;
			const bool got = bus::read(alpha::DISPATCH_START, 1, &status, false) == ModbusResult::ok;
			if (got && status == 0) return result;
			readOk = readOk || got;
		}
		LOGF("Dispatch: stop written, but 0x0880 %s", readOk ? "still reads 1" : "couldn't be read back");
		result.ok = false;
		result.reason = readOk ? "still on" : "no read-back";
		return result;
	}
}

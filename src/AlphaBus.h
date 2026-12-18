/*
AlphaBus.h - the one way to talk to the inverter: register reads/writes with a short cache.

The front panel and every Modbus TCP client share one RS485 link, which (depending on the
inverter) may manage only a few requests a second.  Register values are cached for
REGISTER_CACHE_SECONDS (10s by default: AlphaESS's own systems refresh at most every 10s), so
several clients asking for the same registers cost one RS485 read.  Writes go straight through
and drop the written registers from the cache.
*/
#pragma once

#include "ModbusRtu.h"

namespace bus
{
	struct Stats
	{
		uint32_t transactions = 0;		// Requests sent over RS485
		uint32_t cacheHits = 0;			// Reads answered from the cache
		uint32_t failures = 0;			// No reply / bad reply, even after retrying
		uint32_t retriesThatWorked = 0;	// Failed once, worked on the retry
	};

	void begin(uint32_t baudRate);
	void setBaudRate(uint32_t baudRate);
	uint32_t baudRate();

	// Read holding registers (0x03).  exceptionCode is set when the result is exception.
	ModbusResult read(uint16_t start, uint16_t count, uint16_t* values, bool allowCache = true, uint8_t* exceptionCode = nullptr);
	ModbusResult writeSingle(uint16_t reg, uint16_t value, uint8_t* exceptionCode = nullptr);
	ModbusResult writeMultiple(uint16_t start, const uint16_t* values, uint16_t count, uint8_t* exceptionCode = nullptr);

	// Convenience for the front panel.
	ModbusResult readInt16(uint16_t reg, int32_t& out);
	ModbusResult readUInt16(uint16_t reg, int32_t& out);
	ModbusResult readInt32(uint16_t reg, int32_t& out);

	void clearCache();
	const Stats& stats();
	size_t cachedRegisters();
}

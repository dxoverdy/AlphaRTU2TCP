#include "AlphaBus.h"

#include <unordered_map>

#include "config.h"
#include "Log.h"

namespace
{
	constexpr uint8_t FN_READ_HOLDING = 0x03;
	constexpr uint8_t FN_WRITE_MULTIPLE = 0x10;
	constexpr uint16_t MAX_READ = 125;		// Modbus limit for 0x03 (the V1.23 document gives no lower one)
	constexpr uint16_t MAX_WRITE = 123;		// Modbus limit for 0x10
	constexpr size_t MAX_CACHED = 1024;		// Registers; ~20KB at most

	struct Cached
	{
		uint16_t value;
		uint32_t at;
	};

	ModbusRtu rtu;
	std::unordered_map<uint16_t, Cached> cache;
	bus::Stats counters;

	bool fresh(const Cached& c, uint32_t now)
	{
		return now - c.at < REGISTER_CACHE_SECONDS * 1000UL;
	}

	// Answer from the cache only if every register in the range is there and fresh.
	bool fromCache(uint16_t start, uint16_t count, uint16_t* values)
	{
		if (REGISTER_CACHE_SECONDS == 0)
		{
			return false;
		}
		const uint32_t now = millis();
		for (uint16_t i = 0; i < count; i++)
		{
			const auto it = cache.find(static_cast<uint16_t>(start + i));
			if (it == cache.end() || !fresh(it->second, now))
			{
				return false;
			}
			values[i] = it->second.value;
		}
		return true;
	}

	void store(uint16_t start, uint16_t count, const uint16_t* values)
	{
		if (REGISTER_CACHE_SECONDS == 0)
		{
			return;
		}
		const uint32_t now = millis();
		if (cache.size() + count > MAX_CACHED)
		{
			// Drop stale entries first; if still too big, start again.
			for (auto it = cache.begin(); it != cache.end();)
			{
				it = fresh(it->second, now) ? std::next(it) : cache.erase(it);
			}
			if (cache.size() + count > MAX_CACHED)
			{
				cache.clear();
			}
		}
		for (uint16_t i = 0; i < count; i++)
		{
			cache[static_cast<uint16_t>(start + i)] = { values[i], now };
		}
	}

	void forget(uint16_t start, uint16_t count)
	{
		for (uint16_t i = 0; i < count; i++)
		{
			cache.erase(static_cast<uint16_t>(start + i));
		}
	}

	ModbusResult send(const uint8_t* request, size_t length, uint8_t* reply, size_t& replyLength, uint8_t* exceptionCode)
	{
		counters.transactions++;
		ModbusResult r = rtu.transact(request, length, reply, replyLength);
		for (uint8_t attempt = 0; attempt < RS485_RETRIES && r != ModbusResult::ok && r != ModbusResult::exception &&
								  r != ModbusResult::invalid; attempt++)
		{
			const ModbusResult first = r;
			r = rtu.transact(request, length, reply, replyLength);
			if (r == ModbusResult::ok || r == ModbusResult::exception)
			{
				counters.retriesThatWorked++;
				LOGF("RS485: %s, retry OK", modbusResultName(first));
			}
		}
		if (r == ModbusResult::exception && exceptionCode)
		{
			*exceptionCode = replyLength >= 2 ? reply[1] : 0;
		}
		if (r != ModbusResult::ok && r != ModbusResult::exception)
		{
			counters.failures++;
		}
		return r;
	}
}

namespace bus
{
	void begin(uint32_t baudRate) { rtu.begin(baudRate, ALPHA_SLAVE_ID); }
	void setBaudRate(uint32_t baudRate) { rtu.setBaudRate(baudRate); clearCache(); }
	uint32_t baudRate() { return rtu.baudRate(); }

	ModbusResult read(uint16_t start, uint16_t count, uint16_t* values, bool allowCache, uint8_t* exceptionCode)
	{
		if (count == 0 || count > MAX_READ)
		{
			return ModbusResult::invalid;
		}
		if (allowCache && fromCache(start, count, values))
		{
			counters.cacheHits++;
			return ModbusResult::ok;
		}

		const uint8_t request[] = { FN_READ_HOLDING, static_cast<uint8_t>(start >> 8), static_cast<uint8_t>(start & 0xFF),
									static_cast<uint8_t>(count >> 8), static_cast<uint8_t>(count & 0xFF) };
		uint8_t reply[ModbusRtu::MAX_PDU];
		size_t replyLength = 0;
		const ModbusResult r = send(request, sizeof(request), reply, replyLength, exceptionCode);
		if (r != ModbusResult::ok)
		{
			return r;
		}
		// fn, byteCount, data: anything else is a malformed reply.
		if (reply[0] != FN_READ_HOLDING || replyLength < 2 || reply[1] != count * 2 || replyLength != 2u + reply[1])
		{
			counters.failures++;
			return ModbusResult::badCrc;
		}
		for (uint16_t i = 0; i < count; i++)
		{
			values[i] = static_cast<uint16_t>((reply[2 + i * 2] << 8) | reply[3 + i * 2]);
		}
		store(start, count, values);
		return ModbusResult::ok;
	}

	// Sent to the inverter as function 16 with one register, never function 06: a SMILE-B3 doesn't
	// answer function 06 at all (tested 2026-12-17: every 06 write timed out, every 16 write
	// worked), and AlphaESS's dispatch guide names 0x10 as "the function code for writing".  So a
	// Modbus TCP client's function 06 works too - the gateway still replies to it as function 06.
	ModbusResult writeSingle(uint16_t reg, uint16_t value, uint8_t* exceptionCode)
	{
		return writeMultiple(reg, &value, 1, exceptionCode);
	}

	ModbusResult writeMultiple(uint16_t start, const uint16_t* values, uint16_t count, uint8_t* exceptionCode)
	{
		if (count == 0 || count > MAX_WRITE)
		{
			return ModbusResult::invalid;
		}
		uint8_t request[6 + MAX_WRITE * 2];
		size_t n = 0;
		request[n++] = FN_WRITE_MULTIPLE;
		request[n++] = static_cast<uint8_t>(start >> 8);
		request[n++] = static_cast<uint8_t>(start & 0xFF);
		request[n++] = static_cast<uint8_t>(count >> 8);
		request[n++] = static_cast<uint8_t>(count & 0xFF);
		request[n++] = static_cast<uint8_t>(count * 2);
		for (uint16_t i = 0; i < count; i++)
		{
			request[n++] = static_cast<uint8_t>(values[i] >> 8);
			request[n++] = static_cast<uint8_t>(values[i] & 0xFF);
		}
		uint8_t reply[ModbusRtu::MAX_PDU];
		size_t replyLength = 0;
		// The inverter may clamp or reject values, so re-read rather than caching what we wrote.
		forget(start, count);
		return send(request, n, reply, replyLength, exceptionCode);
	}

	ModbusResult readInt16(uint16_t reg, int32_t& out)
	{
		uint16_t v;
		const ModbusResult r = read(reg, 1, &v);
		if (r == ModbusResult::ok) out = static_cast<int16_t>(v);
		return r;
	}

	ModbusResult readUInt16(uint16_t reg, int32_t& out)
	{
		uint16_t v;
		const ModbusResult r = read(reg, 1, &v);
		if (r == ModbusResult::ok) out = v;
		return r;
	}

	ModbusResult readInt32(uint16_t reg, int32_t& out)
	{
		uint16_t v[2];
		const ModbusResult r = read(reg, 2, v);
		if (r == ModbusResult::ok) out = static_cast<int32_t>((static_cast<uint32_t>(v[0]) << 16) | v[1]);
		return r;
	}

	void clearCache() { cache.clear(); }
	const Stats& stats() { return counters; }
	size_t cachedRegisters() { return cache.size(); }
}

#include "AlphaBus.h"

#include <unordered_map>
#include <WiFi.h>

#include "config.h"
#include "Alpha.h"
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

	// ---- Relay to the inverter's own Modbus TCP server ----
	constexpr uint16_t RELAY_PORT = MODBUS_TCP_RELAY_PORT;
	constexpr uint32_t RELAY_TIMEOUT_MS = 1500;
	uint32_t relayIp = 0;
	NetworkClient relay;
	uint16_t relayTid = 0;

	// Same contract as ModbusRtu::transact: request/reply are PDUs (function code first).
	ModbusResult relayTransact(const uint8_t* request, size_t length, uint8_t* reply, size_t& replyLength)
	{
		replyLength = 0;
		if (!relay.connected())
		{
			relay.stop();
			if (!relay.connect(IPAddress(relayIp), RELAY_PORT, RELAY_TIMEOUT_MS))
			{
				return ModbusResult::noResponse;
			}
			relay.setNoDelay(true);
		}
		while (relay.available())
		{
			relay.read();		// Anything left over from a request that timed out
		}
		relayTid++;
		uint8_t frame[7 + ModbusRtu::MAX_PDU];
		frame[0] = relayTid >> 8;
		frame[1] = relayTid & 0xFF;
		frame[2] = 0;
		frame[3] = 0;
		frame[4] = static_cast<uint8_t>((length + 1) >> 8);
		frame[5] = static_cast<uint8_t>((length + 1) & 0xFF);
		frame[6] = ALPHA_SLAVE_ID;
		memcpy(&frame[7], request, length);
		relay.write(frame, 7 + length);

		// Read whole frames until ours arrives (a late reply to an earlier request is skipped).
		const uint32_t start = millis();
		uint8_t in[7 + ModbusRtu::MAX_PDU];
		size_t got = 0;
		while (millis() - start < RELAY_TIMEOUT_MS)
		{
			if (!relay.available())
			{
				delay(1);
				continue;
			}
			got += relay.read(in + got, sizeof(in) - got);
			while (got >= 7)
			{
				const size_t frameLength = 6 + ((in[4] << 8) | in[5]);
				if (frameLength < 8 || frameLength > sizeof(in))
				{
					relay.stop();		// Not Modbus TCP: start afresh next time
					return ModbusResult::badCrc;
				}
				if (got < frameLength)
				{
					break;
				}
				const bool ours = ((in[0] << 8) | in[1]) == relayTid;
				if (ours)
				{
					replyLength = frameLength - 7;
					memcpy(reply, &in[7], replyLength);
					return (reply[0] & 0x80) ? ModbusResult::exception : ModbusResult::ok;
				}
				memmove(in, in + frameLength, got - frameLength);
				got -= frameLength;
			}
		}
		relay.stop();
		return ModbusResult::noResponse;
	}

	ModbusResult transport(const uint8_t* request, size_t length, uint8_t* reply, size_t& replyLength)
	{
		return relayIp ? relayTransact(request, length, reply, replyLength) : rtu.transact(request, length, reply, replyLength);
	}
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

	// The live power figures, refreshed as one set.  House load = grid + inverter + PV meter, and
	// readers (panel, Home Assistant) read them one at a time: if each came from the cache at a
	// different age, a load that changes by the second gave nonsense sums - even negative house
	// load (seen 2026-12-19 with the battery swinging +-600W).  So when any of them is read from the
	// inverter, the rest are read straight after (~0.2s in all), and they age out of the cache together.
	struct Range
	{
		uint16_t start;
		uint16_t count;
	};
	const Range POWER_SET[] = {
		{ alpha::GRID_TOTAL_ACTIVE_POWER, 2 },
		{ alpha::PV_METER_TOTAL_ACTIVE_POWER, 2 },
		{ alpha::BATTERY_POWER, 1 },
		{ alpha::INVERTER_POWER_TOTAL, 2 },
		{ alpha::PV_BLOCK_START, alpha::PV_BLOCK_COUNT },
	};
	bool refreshingPowerSet = false;

	bool overlaps(const Range& r, uint16_t start, uint16_t count)
	{
		return start < r.start + r.count && r.start < start + count;
	}

	bool searching = false;
	uint8_t consecutiveFailures = 0;
	uint32_t pausedUntil = 0;		// 0 = not paused
	bool testing = false;			// The single request after a pause

	ModbusResult send(const uint8_t* request, size_t length, uint8_t* reply, size_t& replyLength, uint8_t* exceptionCode)
	{
		if (!searching && pausedUntil)
		{
			if (static_cast<int32_t>(millis() - pausedUntil) < 0)
			{
				counters.skipped++;
				replyLength = 0;
				return ModbusResult::noResponse;
			}
			testing = true;			// Pause over: one plain attempt decides
		}
		counters.transactions++;
		ModbusResult r = transport(request, length, reply, replyLength);
		const uint8_t retries = (searching || testing) ? 0 : RS485_RETRIES;
		for (uint8_t attempt = 0; attempt < retries && r != ModbusResult::ok && r != ModbusResult::exception &&
								  r != ModbusResult::invalid; attempt++)
		{
			const ModbusResult first = r;
			r = transport(request, length, reply, replyLength);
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
		if (r == ModbusResult::ok || r == ModbusResult::exception)
		{
			if (pausedUntil)
			{
				LOGF("RS485: inverter answering again");
			}
			consecutiveFailures = 0;
			pausedUntil = 0;
			testing = false;
		}
		else if (r != ModbusResult::invalid)
		{
			counters.failures++;
			bool pause = !searching && (testing || ++consecutiveFailures >= RS485_FAILURES_BEFORE_PAUSE);
			if (pause && !testing)
			{
				// Is the inverter really silent, or just not answering these particular registers?
				// (A B3 ignores reads of registers it doesn't have.)  Ask for one every model has.
				const uint8_t health[] = { 0x03, 0x10, 0x00, 0x00, 0x01 };		// Grid regulation, 0x1000
				uint8_t healthReply[8];
				size_t healthLength = 0;
				counters.transactions++;
				const ModbusResult h = transport(health, sizeof(health), healthReply, healthLength);
				if (h == ModbusResult::ok || h == ModbusResult::exception)
				{
					consecutiveFailures = 0;
					pause = false;
				}
			}
			if (pause)
			{
				if (!pausedUntil)
				{
					LOGF("RS485: inverter not answering - pausing requests for %lus at a time",
						 static_cast<unsigned long>(RS485_PAUSE_MS / 1000));
				}
				pausedUntil = (millis() + RS485_PAUSE_MS) | 1;
				testing = false;
			}
		}
		return r;
	}
}

namespace bus
{
	void begin(uint32_t baudRate) { rtu.begin(baudRate, ALPHA_SLAVE_ID); }
	void setRelay(uint32_t inverterIp)
	{
		if (inverterIp == relayIp) return;
		relay.stop();
		relayIp = inverterIp;
		pausedUntil = 0;
		consecutiveFailures = 0;
		clearCache();
		if (inverterIp) LOGF("Bus: relaying to the inverter's own Modbus TCP at %s", IPAddress(inverterIp).toString().c_str());
		else LOGF("Bus: back to RS485");
	}
	bool relaying() { return relayIp != 0; }
	void setSearching(bool on) { searching = on; if (on) { pausedUntil = 0; consecutiveFailures = 0; testing = false; } }
	bool paused() { return pausedUntil != 0 && static_cast<int32_t>(millis() - pausedUntil) < 0; }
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

		if (REGISTER_CACHE_SECONDS != 0 && !refreshingPowerSet && !searching)
		{
			bool inSet = false;
			for (const Range& r : POWER_SET) inSet = inSet || overlaps(r, start, count);
			if (inSet)
			{
				refreshingPowerSet = true;
				uint16_t scratch[alpha::PV_BLOCK_COUNT];
				for (const Range& r : POWER_SET)
				{
					if (!overlaps(r, start, count) && read(r.start, r.count, scratch, false) != ModbusResult::ok) break;
				}
				refreshingPowerSet = false;
			}
		}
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

#include "ClockSync.h"

#include <stdlib.h>
#include <sys/time.h>

#include "config.h"
#include "AlphaBus.h"
#include "Inverter.h"
#include "Log.h"
#include "Settings.h"
#include "TimeZones.h"

namespace
{
	constexpr uint16_t CLOCK_REG = 0x0740;
	constexpr time_t VALID_AFTER = 1700000000;		// 2023: anything earlier means NTP hasn't answered
	constexpr uint32_t RETRY_MS = 5UL * 60 * 1000;	// After a failed scheduled sync

	bool started = false;
	uint32_t lastSyncAt = 0;		// millis()
	bool synced = false;			// lastSyncAt is valid
	uint32_t lastAttemptAt = 0;
	int32_t lastCorrection = 0;
	int lastIsDst = -1;				// Daylight saving last seen (-1 = not known yet)
	uint32_t lastDstCheckAt = 0;

	// Check the inverter soon, whatever the sync interval (time zone or daylight saving changed).
	void checkSoon()
	{
		synced = false;
		lastAttemptAt = 0;
	}

	int isDstNow()
	{
		const time_t now = time(nullptr);
		struct tm t;
		localtime_r(&now, &t);
		return t.tm_isdst > 0 ? 1 : 0;
	}

	// Inverter registers <-> time_t, both as wall-clock time in the chosen time zone.
	time_t fromRegisters(const uint16_t r[3])
	{
		struct tm t = {};
		t.tm_year = 100 + (r[0] >> 8);
		t.tm_mon = (r[0] & 0xFF) - 1;
		t.tm_mday = r[1] >> 8;
		t.tm_hour = r[1] & 0xFF;
		t.tm_min = r[2] >> 8;
		t.tm_sec = r[2] & 0xFF;
		t.tm_isdst = -1;
		if (t.tm_mon < 0 || t.tm_mon > 11 || t.tm_mday < 1 || t.tm_mday > 31 || t.tm_hour > 23 || t.tm_min > 59 || t.tm_sec > 60)
		{
			return 0;
		}
		return mktime(&t);
	}

	void toRegisters(time_t when, uint16_t r[3])
	{
		struct tm t;
		localtime_r(&when, &t);
		r[0] = static_cast<uint16_t>(((t.tm_year - 100) << 8) | (t.tm_mon + 1));
		r[1] = static_cast<uint16_t>((t.tm_mday << 8) | t.tm_hour);
		r[2] = static_cast<uint16_t>((t.tm_min << 8) | t.tm_sec);
	}
}

namespace clocksync
{
	void begin()
	{
		const char* zone = settings::get().timeZone;
		configTzTime(timezones::posixFor(zone), CLOCK_NTP_SERVER_1, CLOCK_NTP_SERVER_2);
		started = true;
		LOGF("Clock: time zone %s", zone);
	}

	void applyTimeZone()
	{
		const char* zone = settings::get().timeZone;
		setenv("TZ", timezones::posixFor(zone), 1);
		tzset();
		lastIsDst = -1;
		checkSoon();
		LOGF("Clock: time zone now %s", zone);
	}

	bool internetTimeKnown()
	{
		return started && time(nullptr) > VALID_AFTER;
	}

	Reading read()
	{
		Reading r;
		r.internetOk = internetTimeKnown();
		uint16_t regs[3];
		if (inverter::online() && bus::read(CLOCK_REG, 3, regs, false) == ModbusResult::ok)
		{
			r.inverter = fromRegisters(regs);
			r.inverterOk = r.inverter != 0;
		}
		r.internet = time(nullptr);	// After the read, so the comparison isn't skewed by the RS485 time
		if (r.inverterOk && r.internetOk)
		{
			r.offsetSeconds = static_cast<int32_t>(r.inverter - r.internet);
		}
		return r;
	}

	bool syncNow(Reading& after)
	{
		lastAttemptAt = millis();
		const Reading before = read();
		if (!before.internetOk || !inverter::online())
		{
			after = before;
			return false;
		}

		// The inverter only holds whole seconds: write just after a second ticks over.
		struct timeval tv;
		gettimeofday(&tv, nullptr);
		delay((1000000 - tv.tv_usec) / 1000 + 20);
		uint16_t regs[3];
		toRegisters(time(nullptr), regs);
		const bool ok = bus::writeMultiple(CLOCK_REG, regs, 3) == ModbusResult::ok;

		delay(1100);		// Let the inverter's clock tick at least once before reading back
		after = read();
		if (ok)
		{
			lastSyncAt = millis();
			synced = true;
			lastCorrection = before.inverterOk ? before.offsetSeconds : 0;
			LOGF("Clock: inverter was %+lds, set from internet time; now %+lds", static_cast<long>(lastCorrection),
				 static_cast<long>(after.offsetSeconds));
		}
		else
		{
			LOGF("Clock: writing the inverter clock failed");
		}
		return ok;
	}

	void loop()
	{
		const uint8_t hours = settings::get().clockSyncHours;
		if (hours == 0 || !internetTimeKnown() || !inverter::online())
		{
			return;
		}
		const uint32_t now = millis();

		// When daylight saving starts or ends, put the inverter's clock right now rather than
		// at the next scheduled sync (AlphaESS's cloud may already have done it: then it's left alone).
		if (now - lastDstCheckAt >= 10000)
		{
			lastDstCheckAt = now;
			const int dst = isDstNow();
			if (lastIsDst >= 0 && dst != lastIsDst)
			{
				LOGF("Clock: daylight saving %s, checking the inverter", dst ? "started" : "ended");
				checkSoon();
			}
			lastIsDst = dst;
		}

		const bool due = !synced || now - lastSyncAt >= hours * 3600000UL;
		if (!due || (lastAttemptAt && now - lastAttemptAt < RETRY_MS))
		{
			return;
		}
		lastAttemptAt = now;
		const Reading r = read();
		if (!r.inverterOk)
		{
			return;
		}
		if (abs(r.offsetSeconds) < static_cast<int32_t>(CLOCK_SYNC_MIN_DRIFT_SECONDS))
		{
			lastSyncAt = now;		// Close enough: count it as checked
			synced = true;
			lastCorrection = r.offsetSeconds;
			LOGF("Clock: inverter within %lds of internet time, left alone", static_cast<long>(r.offsetSeconds));
			return;
		}
		Reading after;
		syncNow(after);
	}

	uint32_t lastSyncAgeSeconds()
	{
		return synced ? (millis() - lastSyncAt) / 1000 : UINT32_MAX;
	}

	int32_t lastCorrectionSeconds()
	{
		return lastCorrection;
	}
}

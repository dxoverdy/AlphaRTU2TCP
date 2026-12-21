#include "Inverter.h"

#include "config.h"
#include "pins.h"
#include "Alpha.h"
#include "AlphaBus.h"
#include "Dispatch.h"
#include "Log.h"
#include "Scaling.h"
#include "Timing.h"

namespace
{
	constexpr uint32_t KNOWN_BAUD_RATES[] = { 9600, 115200, 256000, 19200, 57600, 38400, 14400, 4800 };	// 0x0810 offers 9600/115200/256000
	constexpr size_t KNOWN_BAUD_RATE_COUNT = sizeof(KNOWN_BAUD_RATES) / sizeof(KNOWN_BAUD_RATES[0]);
	constexpr uint32_t BAUD_ATTEMPT_INTERVAL_MS = 2000;		// Keeps the panel responsive with no inverter
	constexpr uint32_t SNAPSHOT_INTERVAL_MS = 5000;
	constexpr uint32_t LED_FLASH_MS = 30;

	bool isOnline = false;
	size_t baudIndex = 0;
	Interval baudTimer(BAUD_ATTEMPT_INTERVAL_MS, true);
	Interval snapshotTimer(SNAPSHOT_INTERVAL_MS, true);
	bool refreshRequested = false;
	uint32_t dispatchIdleSince = 0;		// 0 = battery not idle during a charge/discharge dispatch
	uint32_t ledOnAt = 0;
	bool ledOn = false;

	inverter::Snapshot snap;
	char serial[2 * alpha::EMS_SERIAL_NUMBER_COUNT + 1] = "";
	char status[40] = "Starting";

	void setLed(bool on)
	{
		digitalWrite(PIN_STATUS_LED, (on == STATUS_LED_ACTIVE_HIGH) ? HIGH : LOW);
		ledOn = on;
	}

	bool ok(ModbusResult r)
	{
		if (r != ModbusResult::ok)
		{
			snprintf(status, sizeof(status), "%s", modbusResultShort(r));
			return false;
		}
		return true;
	}

	void readSerialNumber()
	{
		uint16_t words[alpha::EMS_SERIAL_NUMBER_COUNT];
		if (!ok(bus::read(alpha::EMS_SERIAL_NUMBER, alpha::EMS_SERIAL_NUMBER_COUNT, words)))
		{
			return;
		}
		size_t n = 0;
		for (uint16_t w : words)
		{
			const char pair[2] = { static_cast<char>(w >> 8), static_cast<char>(w & 0xFF) };
			for (char c : pair)
			{
				if (c >= 0x21 && c <= 0x7E)		// Printable, skip padding
				{
					serial[n++] = c;
				}
			}
		}
		serial[n] = '\0';
		LOGF("Inverter serial number: %s", serial);
	}

	void tryNextBaudRate()
	{
		const uint32_t baud = ALPHA_BAUD_RATE ? ALPHA_BAUD_RATE : KNOWN_BAUD_RATES[baudIndex];
		baudIndex = (baudIndex + 1) % KNOWN_BAUD_RATE_COUNT;
		LOGF("Trying inverter at %lu baud", static_cast<unsigned long>(baud));

		bus::setBaudRate(baud);
		uint16_t value;
		bus::setSearching(true);
		const ModbusResult r = bus::read(alpha::GRID_REGULATION, 1, &value, false);
		bus::setSearching(false);
		if (r == ModbusResult::ok)
		{
			LOGF("Inverter answered at %lu baud", static_cast<unsigned long>(baud));
			isOnline = true;
			snprintf(status, sizeof(status), "Online %lu baud", static_cast<unsigned long>(baud));
			inverter::flashLed();
			readSerialNumber();
		}
		else
		{
			snprintf(status, sizeof(status), "Search %lu: %s", static_cast<unsigned long>(baud), modbusResultShort(r));
		}
	}

	bool readSolar(int32_t& watts, int32_t& meter)
	{
		uint16_t pv[alpha::PV_BLOCK_COUNT];
		if (!ok(bus::readInt32(alpha::PV_METER_TOTAL_ACTIVE_POWER, meter)) || !ok(bus::read(alpha::PV_BLOCK_START, alpha::PV_BLOCK_COUNT, pv)))
		{
			return false;
		}
		watts = meter;
		for (uint16_t s = 0; s < alpha::PV_STRING_COUNT; s++)
		{
			const uint16_t i = s * alpha::PV_STRING_STRIDE;
			watts += static_cast<int32_t>((static_cast<uint32_t>(pv[i]) << 16) | pv[i + 1]);
		}
		return true;
	}

	/*
	refreshSnapshot - stops at the first failure, so an unplugged cable costs one timeout.
	*/
	void refreshSnapshot()
	{
		inverter::Snapshot next;
		int32_t v = 0;
		inverter::flashLed();

		uint16_t dispatch[alpha::DISPATCH_BLOCK_COUNT];
		if (!ok(bus::read(alpha::DISPATCH_START, alpha::DISPATCH_BLOCK_COUNT, dispatch))) { snap.valid = false; return; }
		const int32_t power = static_cast<int32_t>((static_cast<uint32_t>(dispatch[1]) << 16) | dispatch[2]);
		if (dispatch[0] != 1) next.mode = inverter::Mode::normal;
		else if (dispatch[5] != alpha::DISPATCH_MODE_SOC_CONTROL) next.mode = inverter::Mode::dispatchOther;
		else next.mode = power < alpha::DISPATCH_POWER_OFFSET ? inverter::Mode::charging
					   : power > alpha::DISPATCH_POWER_OFFSET ? inverter::Mode::discharging : inverter::Mode::holding;

		if (!ok(bus::readUInt16(alpha::BATTERY_SOC, v))) { snap.valid = false; return; }
		next.socTenths = static_cast<uint16_t>(v * scaling::factor(scaling::BATTERY_SOC) * 10.0f + 0.5f);
		if (!ok(bus::readInt16(alpha::BATTERY_POWER, next.batteryWatts))) { snap.valid = false; return; }
		if (!ok(bus::readInt32(alpha::GRID_TOTAL_ACTIVE_POWER, next.gridWatts))) { snap.valid = false; return; }
		int32_t pvMeter = 0;
		if (!readSolar(next.solarWatts, pvMeter)) { snap.valid = false; return; }

		// House load from the AC side: grid + inverter output + AC-coupled PV.  (Grid + battery + PV
		// would count the inverter's ~5-9% conversion loss as load whenever the battery is busy.)
		// DC PV strings are already inside the inverter's AC figure.
		uint16_t inv[2];
		if (!ok(bus::read(alpha::INVERTER_POWER_TOTAL, 2, inv))) { snap.valid = false; return; }
		const int32_t inverterWatts = (inv[0] == 0 && inv[1] >= 0x8000)
			? static_cast<int16_t>(inv[1])											// SMILE-B3: int16 in the low register
			: static_cast<int32_t>((static_cast<uint32_t>(inv[0]) << 16) | inv[1]);	// as documented: int32
		next.loadWatts = next.gridWatts + inverterWatts + pvMeter;
		next.valid = true;
		next.takenAt = millis();
		snap = next;

		// Auto-stop: see DISPATCH_AUTO_STOP in config.h.
		const bool working = next.mode == inverter::Mode::charging || next.mode == inverter::Mode::discharging;
		const bool idle = next.batteryWatts > -DISPATCH_IDLE_WATTS && next.batteryWatts < DISPATCH_IDLE_WATTS;
		if (!DISPATCH_AUTO_STOP || !working || !idle)
		{
			dispatchIdleSince = 0;
		}
		else if (dispatchIdleSince == 0)
		{
			dispatchIdleSince = next.takenAt | 1;	// | 1: never 0 once set
		}
		else if (next.takenAt - dispatchIdleSince >= DISPATCH_IDLE_STOP_SECONDS * 1000UL)
		{
			LOGF("Dispatch: battery idle for %lus at %u.%u%% SOC (target reached) - ending dispatch",
				 static_cast<unsigned long>(DISPATCH_IDLE_STOP_SECONDS), next.socTenths / 10, next.socTenths % 10);
			dispatchIdleSince = 0;
			dispatch::stop();
		}
		snprintf(status, sizeof(status), "Online %lu baud", static_cast<unsigned long>(bus::baudRate()));
	}
}

namespace inverter
{
	void begin()
	{
		pinMode(PIN_STATUS_LED, OUTPUT);
		setLed(false);
		bus::begin(ALPHA_BAUD_RATE ? ALPHA_BAUD_RATE : KNOWN_BAUD_RATES[0]);
		snprintf(status, sizeof(status), "Searching...");
	}

	void loop()
	{
		if (ledOn && millis() - ledOnAt >= LED_FLASH_MS)
		{
			setLed(false);
		}
		if (!isOnline)
		{
			if (baudTimer.due())
			{
				tryNextBaudRate();
			}
			return;
		}
		if (snapshotTimer.due() || refreshRequested)
		{
			refreshRequested = false;
			refreshSnapshot();
		}
	}

	bool online() { return isOnline; }
	const char* serialNumber() { return serial; }
	const char* statusText() { return status; }
	const Snapshot& snapshot() { return snap; }
	void refreshSoon() { refreshRequested = true; }

	const char* modeName(Mode mode)
	{
		switch (mode)
		{
		case Mode::normal: return "Normal";
		case Mode::charging: return "Force charge";
		case Mode::discharging: return "Force discharge";
		case Mode::holding: return "Hold";
		case Mode::dispatchOther: return "Dispatch";
		default: return "Unknown";
		}
	}

	void flashLed()
	{
		setLed(true);
		ledOnAt = millis();
	}
}

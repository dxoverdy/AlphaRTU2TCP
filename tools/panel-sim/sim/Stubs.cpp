/*
Stubs.cpp - simulator-only stand-ins for the modules the real Ui.cpp calls, returning what a
healthy SMILE-B3 install looks like.  Nothing here talks to hardware or the network.
*/
#include <deque>
#include <map>

#include "Sim.h"
#include "AlphaBus.h"
#include "ClockSync.h"
#include "Dispatch.h"
#include "Display.h"
#include "EthBridge.h"
#include "Inverter.h"
#include "ModbusTcp.h"
#include "Net.h"
#include "NetLog.h"

SerialShim Serial;
EspShim ESP;
WiFiShim WiFi;

namespace sim
{
	uint32_t nowMs = 0;
	uint8_t shown[W * H] = {};
	bool captureBusy = false;
	std::deque<KeyEvent> keys;

	void pushKey(Key key, bool repeat, uint32_t heldMs) { keys.push_back({ key, repeat, heldMs }); }

	// 18 Dec 2026 14:32:05 UTC when the simulated clock started.
	constexpr time_t START_EPOCH = 1797604325;
	uint32_t startMs = 0;
	void setStart(uint32_t ms) { startMs = ms; }
	time_t epochNow() { return START_EPOCH + static_cast<time_t>((nowMs - startMs) / 1000); }
}

// The clock page shows time(nullptr) as the internet time: make it the simulated time.
extern "C" time_t time(time_t* t)
{
	const time_t now = sim::epochNow();
	if (t) *t = now;
	return now;
}

void logPrintf(const char* fmt, ...)
{
	(void)fmt;		// Quiet: the panel's LOGF lines aren't wanted in the tour output
}

const char* modbusResultName(ModbusResult r) { return r == ModbusResult::ok ? "ok" : "failed"; }
const char* modbusResultShort(ModbusResult r) { return r == ModbusResult::ok ? "OK" : "NO-RSP"; }

// ---------------------------------------------------------------------------------------------
// Display and buttons
// ---------------------------------------------------------------------------------------------
namespace
{
	Adafruit_SH1106G oled;
	bool isAwake = true;
}

namespace display
{
	void begin() {}
	bool present() { return true; }
	Adafruit_SH1106G& gfx() { return oled; }
	void show() { if (isAwake) oled.display(); }
	void setAwake(bool awake) { isAwake = awake; }
	bool awake() { return isAwake; }
	void showOta(const char*, int) {}
}

namespace buttons
{
	void begin() {}
	bool next(KeyEvent& e)
	{
		if (sim::keys.empty()) return false;
		e = sim::keys.front();
		sim::keys.pop_front();
		return true;
	}
	const char* name(Key key)
	{
		switch (key)
		{
		case Key::up: return "UP";
		case Key::down: return "DOWN";
		case Key::left: return "LEFT";
		case Key::right: return "RIGHT";
		case Key::mid: return "MID";
		case Key::set: return "SET";
		case Key::back: return "BACK";
		}
		return "?";
	}
}

// ---------------------------------------------------------------------------------------------
// The inverter's registers
// ---------------------------------------------------------------------------------------------
namespace
{
	std::map<uint16_t, uint16_t> regs;
	bus::Stats busStats;

	void setBlock(uint16_t start, std::initializer_list<uint16_t> values)
	{
		for (uint16_t v : values) regs[start++] = v;
	}

	struct RegInit
	{
		RegInit()
		{
			setBlock(0x084F, { 1, 11, 6, 12, 0, 0, 100, 0, 7, 0, 0, 15, 0, 0, 0, 30, 30, 0, 0 });	// Time of use
			setBlock(0x0880, { 0, 0, 32000, 0, 32000, 0, 0, 0, 0 });		// Dispatch: off
			setBlock(0x08D4, { 0, 0 });										// System faults
			setBlock(0x0436, { 0, 0, 0, 0, 0, 0, 0, 0 });					// Inverter warnings / faults
			setBlock(0x011C, { 0, 0, 0, 0 });								// Battery warnings / faults
			setBlock(0x0103, { 257, 3 });									// Charge and discharge allowed, relays closed
			setBlock(0x0440, { 1 });										// Online (on grid)
			setBlock(0x0105, { 4, 1, 321, 1, 12, 323, 3, 2, 210, 1, 2, 240 });	// Cell volts / temps
			setBlock(0x0803, { 0, 5000 });									// AC PV size
			setBlock(0x0801, { 0, 0 });										// DC PV size
			setBlock(0x0800, { 100 });										// Max feed-in
			setBlock(0x0805, { 1 });										// System mode AC
			setBlock(0x0806, { 0 });										// CTs
			setBlock(0x0001, { 0 });
			setBlock(0x0081, { 0 });
			setBlock(0x0807, { 0 });
			setBlock(0x0808, { 0, 0xC0A8, 0x3202, 0xFFFF, 0xFF00, 0xC0A8, 0x3201 });	// Inverter LAN
			setBlock(0x1000, { 16, 0, 0, 40, 100, 1, 100, 2532, 2622, 0, 0, 2622, 1101, 6900, 0, 1840, 2600, 0, 26383, 5200,
							   600, 9990, 12047, 4750, 20101, 4700, 2648, 0 });	// Grid code G99 + trip settings
			busStats.transactions = 18234;
			busStats.cacheHits = 61407;
		}
	} regInit;

	bool clockSynced = false;
	int32_t clockOffset() { return clockSynced ? 0 : -3; }

	void clockRegs(time_t t)
	{
		struct tm tm;
		gmtime_r(&t, &tm);
		regs[0x0740] = static_cast<uint16_t>(((tm.tm_year % 100) << 8) | (tm.tm_mon + 1));
		regs[0x0741] = static_cast<uint16_t>((tm.tm_mday << 8) | tm.tm_hour);
		regs[0x0742] = static_cast<uint16_t>((tm.tm_min << 8) | tm.tm_sec);
	}

	inverter::Snapshot snap;
}

namespace bus
{
	void begin(uint32_t) {}
	void setBaudRate(uint32_t) {}
	uint32_t baudRate() { return 9600; }

	ModbusResult read(uint16_t start, uint16_t count, uint16_t* values, bool, uint8_t*)
	{
		clockRegs(sim::epochNow() + clockOffset());
		for (uint16_t i = 0; i < count; i++) values[i] = regs[start + i];
		busStats.transactions++;
		return ModbusResult::ok;
	}

	ModbusResult writeSingle(uint16_t reg, uint16_t value, uint8_t*)
	{
		regs[reg] = value;
		busStats.transactions++;
		return ModbusResult::ok;
	}

	ModbusResult writeMultiple(uint16_t start, const uint16_t* values, uint16_t count, uint8_t*)
	{
		for (uint16_t i = 0; i < count; i++) regs[start + i] = values[i];
		busStats.transactions++;
		return ModbusResult::ok;
	}

	ModbusResult readInt16(uint16_t reg, int32_t& out) { out = static_cast<int16_t>(regs[reg]); return ModbusResult::ok; }
	ModbusResult readUInt16(uint16_t reg, int32_t& out) { out = regs[reg]; return ModbusResult::ok; }
	ModbusResult readInt32(uint16_t reg, int32_t& out) { out = static_cast<int32_t>((regs[reg] << 16) | regs[reg + 1]); return ModbusResult::ok; }
	void setRelay(uint32_t) {}
	bool relaying() { return false; }
	void setSearching(bool) {}
	bool paused() { return false; }
	void clearCache() {}
	const Stats& stats() { return busStats; }
	size_t cachedRegisters() { return 212; }
}

// ---------------------------------------------------------------------------------------------
// Inverter snapshot, dispatch, clock, network
// ---------------------------------------------------------------------------------------------
namespace inverter
{
	void begin()
	{
		snap.valid = true;
		snap.mode = Mode::normal;
		snap.socTenths = 642;
		snap.batteryWatts = 1240;		// Discharging
		snap.gridWatts = 85;
		snap.solarWatts = 1650;
		snap.loadWatts = 2975;
	}
	void loop() {}
	bool online() { return true; }
	const char* serialNumber() { return "AL70xxxxxxxxxxx"; }
	const char* statusText() { return "Online 9600 baud"; }
	const Snapshot& snapshot() { snap.takenAt = millis(); return snap; }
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
	void refreshSoon() {}
	void flashLed() {}
}

namespace dispatch
{
	Result startMode(uint16_t mode, int32_t signedWatts, uint8_t socPercent, uint32_t seconds)
	{
		const uint32_t power = static_cast<uint32_t>(32000 + signedWatts);
		const uint16_t block[9] = { 1, static_cast<uint16_t>(power >> 16), static_cast<uint16_t>(power & 0xFFFF), 0, 32000, mode,
									static_cast<uint16_t>(socPercent / 0.4 + 0.5), static_cast<uint16_t>(seconds >> 16),
									static_cast<uint16_t>(seconds & 0xFFFF) };
		bus::writeMultiple(0x0880, block, 9);
		Result r;
		r.ok = true;
		return r;
	}

	Result start(Mode mode, uint32_t watts, uint8_t socPercent, uint32_t seconds)
	{
		const bool charge = mode == Mode::charge;
		const int32_t w = static_cast<int32_t>(watts);
		// The house as it would look with the battery now charging (or discharging) at that rate.
		snap.mode = charge ? inverter::Mode::charging : inverter::Mode::discharging;
		snap.batteryWatts = charge ? -w : w;
		snap.gridWatts = snap.loadWatts - snap.solarWatts - snap.batteryWatts;
		return startMode(2, charge ? -w : w, socPercent, seconds);
	}

	Result stop()
	{
		setBlock(0x0880, { 0, 0, 32000, 0, 32000, 0, 0, 0, 0 });
		inverter::begin();
		Result r;
		r.ok = true;
		return r;
	}
}

namespace clocksync
{
	void begin() {}
	void loop() {}
	void applyTimeZone() {}
	Reading read()
	{
		Reading r;
		r.inverterOk = r.internetOk = true;
		r.internet = sim::epochNow();
		r.offsetSeconds = clockOffset();
		r.inverter = r.internet + r.offsetSeconds;
		return r;
	}
	bool syncNow(Reading& after)
	{
		clockSynced = true;
		after = read();
		return true;
	}
	bool internetTimeKnown() { return true; }
	uint32_t lastSyncAgeSeconds() { return clockSynced ? 0 : 3 * 3600; }
	int32_t lastCorrectionSeconds() { return -3; }
}

namespace bridge
{
	void begin() {}
	void loop() {}
	bool started() { return true; }
	bool linkUp() { return true; }
	IPAddress clientIp() { return IPAddress(192, 168, 50, 2); }
	void setForwarding(bool) {}
}

namespace modbustcp
{
	void begin() {}
	void loop() {}
	State state() { return State::gateway; }
	const char* stateName() { return "gateway"; }
	uint8_t clientCount() { return 1; }
}

namespace net
{
	void begin() {}
	void loop() {}
	void serviceOta() {}
	bool wifiConnected() { return true; }
	bool otaInProgress() { return false; }
	const char* hostname() { return "AlphaRTU2TCP"; }
	const char* ssid() { return "HomeWiFi"; }
	const char* builtInSsid() { return "HomeWiFi"; }
	bool onBuiltIn() { return true; }
	bool hasSaved() { return false; }
	uint8_t scan(Network* out, uint8_t max)
	{
		const Network list[] = { { "HomeWiFi", -48, false }, { "HomeWiFi-5G", -61, false }, { "Neighbours", -80, false } };
		uint8_t n = 0;
		for (; n < max && n < 3; n++) out[n] = list[n];
		return n;
	}
	// A join that takes 6 seconds and works, so the tour can show both screens.
	char joining[SSID_SIZE] = "";
	uint32_t joinStart = 0;
	bool joinStarted = false;
	void join(const char*, const char* ssid, const char*)
	{
		snprintf(joining, sizeof(joining), "%s", ssid);
		joinStart = millis();
		joinStarted = true;
	}
	uint32_t joinSeconds() { return joinStarted ? (millis() - joinStart) / 1000 : 0; }
	Join joinState() { return !joinStarted ? Join::none : joinSeconds() < 6 ? Join::trying : Join::joined; }
	const char* joinSsid() { return joining; }
	void forget() {}
}

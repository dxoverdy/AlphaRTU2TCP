/*
AlphaRTU2TCP - main.cpp

Turns an AlphaESS inverter's RS485 (Modbus RTU) port into Modbus TCP on WiFi, routes the
inverter's own Ethernet port out over WiFi so it keeps reporting to the AlphaESS cloud, and adds
a front panel (status, force charge / discharge) for inverters without a display.

Derived from Alpha2MQTT by Daniel Young (https://github.com/dxoverdy/Alpha2MQTT).
Released under the GNU General Public License v3 - see LICENSE.txt.

Settings: include/config.h.  Credentials: include/secrets.h.  Pins: include/pins.h.

Module map:
	Net			WiFi and OTA updates
	EthBridge	W5500 port facing the inverter, NAT routed out over WiFi
	ModbusTcp	Modbus TCP on port 502: RS485 gateway, or forwarded to the inverter's own server
	AlphaBus	all inverter register access, with a short shared cache
	ModbusRtu	Modbus RTU over RS485, with optional pacing
	Inverter	baud discovery, panel snapshot, LED
	Dispatch	force charge / discharge / normal
	Ui			front panel (Buttons, Display, Settings)
*/

#include <Arduino.h>
#include <esp_system.h>
#include <Preferences.h>
#include <WiFi.h>

#include "config.h"
#include "Buttons.h"
#include "ClockSync.h"
#include "Display.h"
#include "EthBridge.h"
#include "Inverter.h"
#include "Log.h"
#include "ModbusTcp.h"
#include "NetLog.h"
#include "Net.h"
#include "Settings.h"
#include "Timing.h"
#include "Ui.h"
#include "WebPanel.h"

namespace
{
	// Survive a crash-reboot (but not a power cycle) so repeated crashes can be detected.
	RTC_NOINIT_ATTR uint32_t crashMagic;
	RTC_NOINIT_ATTR uint8_t crashCount;
	constexpr uint32_t CRASH_MAGIC = 0xA2A2C0DE;

	bool safeMode = false;
	bool bootMarkedGood = false;
	constexpr uint32_t UPTIME_LOG_INTERVAL_MS = 15UL * 60 * 1000;
	uint64_t lastUptimeLog = 0;

	// Count starts by cause in flash, so the log (which a restart wipes) still shows what happened.
	// "power on" = supply lost (or a glitch on EN, or a dip too fast for the brownout detector).
	uint32_t starts = 0, powerLosses = 0, brownouts = 0, crashes = 0;

	void countBoot(esp_reset_reason_t reason);
}

// Start counts for the web panel's status (counted in countBoot below).
namespace diag
{
	uint32_t starts() { return ::starts; }
	uint32_t powerLosses() { return ::powerLosses; }
	uint32_t brownouts() { return ::brownouts; }
	uint32_t crashes() { return ::crashes; }
}

namespace
{
	void countBoot(esp_reset_reason_t reason)
	{
		Preferences p;
		p.begin("boots", false);
		starts = p.getUInt("total", 0) + 1;
		powerLosses = p.getUInt("poweron", 0) + (reason == ESP_RST_POWERON ? 1 : 0);
		brownouts = p.getUInt("brownout", 0) + (reason == ESP_RST_BROWNOUT ? 1 : 0);
		const bool crashed = reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
		crashes = p.getUInt("crash", 0) + (crashed ? 1 : 0);
		p.putUInt("total", starts);
		p.putUInt("poweron", powerLosses);
		p.putUInt("brownout", brownouts);
		p.putUInt("crash", crashes);
		p.end();
		LOGF("Start #%lu since first flash: %lu power loss, %lu brownout, %lu crash/watchdog", static_cast<unsigned long>(starts),
			 static_cast<unsigned long>(powerLosses), static_cast<unsigned long>(brownouts), static_cast<unsigned long>(crashes));
	}

	const char* resetReasonName(esp_reset_reason_t reason)
	{
		switch (reason)
		{
		case ESP_RST_POWERON: return "power on";
		case ESP_RST_SW: return "software restart";
		case ESP_RST_PANIC: return "crash (panic)";
		case ESP_RST_INT_WDT: return "interrupt watchdog";
		case ESP_RST_TASK_WDT: return "task watchdog";
		case ESP_RST_WDT: return "watchdog";
		case ESP_RST_BROWNOUT: return "brownout";
		default: return "other";
		}
	}

	// Repeated crashes soon after boot: come up with WiFi + OTA only, so a fixed build can be sent.
	void evaluateSafeMode(esp_reset_reason_t reason)
	{
		const bool crashed = reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
		if (crashMagic != CRASH_MAGIC || !crashed)
		{
			crashMagic = CRASH_MAGIC;
			crashCount = 0;
		}
		else if (crashCount < UINT8_MAX)
		{
			crashCount++;
		}
		safeMode = SAFE_MODE_CRASH_THRESHOLD > 0 && crashCount >= SAFE_MODE_CRASH_THRESHOLD;
	}

	void housekeeping()
	{
		const uint64_t uptime = uptimeMs();
		if (uptime - lastUptimeLog >= UPTIME_LOG_INTERVAL_MS)
		{
			lastUptimeLog = uptime;
			const uint32_t minutes = static_cast<uint32_t>(uptime / 60000);
			LOGF("Up %luh%02lum, free heap %lu, WiFi RSSI %d; starts %lu (power loss %lu, brownout %lu, crash %lu)",
				 static_cast<unsigned long>(minutes / 60), static_cast<unsigned long>(minutes % 60),
				 static_cast<unsigned long>(ESP.getFreeHeap()), WiFi.RSSI(), static_cast<unsigned long>(starts),
				 static_cast<unsigned long>(powerLosses), static_cast<unsigned long>(brownouts), static_cast<unsigned long>(crashes));
		}
		if (!bootMarkedGood && uptime >= SAFE_MODE_STABLE_SECONDS * 1000ULL)
		{
			bootMarkedGood = true;
			crashCount = 0;
		}
		if (FORCE_RESTART_HOURS > 0 && uptime >= FORCE_RESTART_HOURS * 3600000ULL)
		{
			LOGF("Scheduled restart after %lu hours", static_cast<unsigned long>(FORCE_RESTART_HOURS));
			delay(100);
			ESP.restart();
		}
	}
}

void setup()
{
	Serial.begin(115200);
	const esp_reset_reason_t reason = esp_reset_reason();
	evaluateSafeMode(reason);
	LOGF("");
	LOGF("AlphaRTU2TCP %s - reset reason: %s", FW_VERSION, resetReasonName(reason));
	countBoot(reason);

	settings::begin();
	display::begin();
	buttons::begin();
	ui::begin(safeMode);
	net::begin();
	netlog::begin();
	clocksync::begin();

	if (safeMode)
	{
		LOGF("SAFE MODE after %u crashes: WiFi and OTA only", crashCount);
		return;
	}

	// After WiFi: it creates the TCP/IP stack and event loop these plug into.
	webpanel::begin();
	bridge::begin();
	modbustcp::begin();
	inverter::begin();
}

void loop()
{
	net::loop();
	netlog::loop();
	if (!net::otaInProgress())
	{
		if (!safeMode)
		{
			bridge::loop();
			modbustcp::loop();
			inverter::loop();
			clocksync::loop();
			webpanel::loop();
		}
		ui::loop();
	}
	housekeeping();
}

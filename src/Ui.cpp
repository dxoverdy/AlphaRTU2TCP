#include "Ui.h"

#include <WiFi.h>

#include "config.h"
#include "Buttons.h"
#include "Dispatch.h"
#include "Display.h"
#include "EthBridge.h"
#include "Inverter.h"
#include "AlphaBus.h"
#include "Log.h"
#include "ModbusTcp.h"
#include "Net.h"
#include "Settings.h"
#include "Timing.h"

namespace
{
	// ------------------------------------------------------------------------------------------
	// Layout: header row, rule, five content rows of 10px
	// ------------------------------------------------------------------------------------------
	constexpr int16_t ROW_Y[] = { 12, 22, 32, 42, 52 };
	constexpr uint8_t ROWS = 5;
	constexpr uint32_t STATUS_REDRAW_MS = 1000;
	constexpr uint32_t RESULT_SHOW_MS = 4000;

	enum class State { status, menu, edit, confirm, result };
	enum class MenuId { main, settings };
	enum class Action { none, charge, discharge, stop, saveSetting, restart };

	enum class FieldKind { watts, hours, minutes, percent, seconds };

	struct Field
	{
		const char* label;		// nullptr: shares the previous field's row (e.g. minutes after hours)
		FieldKind kind;
		int32_t value;
		int32_t min;
		int32_t max;
		int32_t step;
		bool wraps;
	};

	struct Editor
	{
		const char* title = "";
		Field fields[4];
		uint8_t count = 0;
		uint8_t focus = 0;
		Action action = Action::none;
		uint8_t settingIndex = 0;		// Which setting, for Action::saveSetting
	};

	struct MenuItem
	{
		const char* label;
	};

	const MenuItem MAIN_MENU[] = { { "Force charge" }, { "Force discharge" }, { "Stop: normal mode" }, { "Settings" } };
	constexpr uint8_t MAIN_MENU_COUNT = sizeof(MAIN_MENU) / sizeof(MAIN_MENU[0]);

	enum SettingIndex : uint8_t
	{
		SET_CHARGE_W, SET_CHARGE_TIME, SET_CHARGE_SOC, SET_DISCHARGE_W, SET_DISCHARGE_TIME, SET_DISCHARGE_SOC,
		SET_MAX_W, SET_SCREEN_TIMEOUT, SET_RESTART, SETTING_COUNT
	};
	const char* const SETTING_LABELS[SETTING_COUNT] = {
		"Charge power", "Charge time", "Charge to SOC", "Dischg power", "Dischg time", "Dischg to SOC",
		"Max power", "Screen off", "Restart device"
	};

	const char* const PAGE_TITLES[] = { "Overview", "Network", "System" };
	constexpr uint8_t PAGE_COUNT = 3;

	bool safe = false;
	State state = State::status;
	uint8_t page = 0;
	MenuId menuId = MenuId::main;
	uint8_t menuIndex = 0;
	uint8_t menuTop = 0;
	Editor editor;
	char resultLines[3][display::COLUMNS + 1] = {};
	uint32_t resultShownAt = 0;
	State resultReturnTo = State::status;

	uint32_t lastActivity = 0;
	uint32_t lastDraw = 0;
	bool dirty = true;
	bool blink = false;

	// ------------------------------------------------------------------------------------------
	// Drawing helpers
	// ------------------------------------------------------------------------------------------
	Adafruit_SH1106G& g() { return display::gfx(); }

	void drawHeader(const char* title)
	{
		g().setTextColor(SH110X_WHITE);
		g().setCursor(0, 0);
		g().print(title);
		char flags[5];
		snprintf(flags, sizeof(flags), "%c%c%c%c", blink ? '*' : ' ', net::wifiConnected() ? 'W' : ' ',
				 bridge::linkUp() ? 'E' : ' ', modbustcp::clientCount() ? 'T' : ' ');
		g().setCursor(display::WIDTH - 24, 0);
		g().print(flags);
		g().drawFastHLine(0, 9, display::WIDTH, SH110X_WHITE);
	}

	// A row with left-aligned and right-aligned text; inverted when highlighted.
	void drawRow(uint8_t row, const char* left, const char* right = nullptr, bool highlight = false)
	{
		if (row >= ROWS)
		{
			return;
		}
		const int16_t y = ROW_Y[row];
		if (highlight)
		{
			g().fillRect(0, y - 1, display::WIDTH, 10, SH110X_WHITE);
			g().setTextColor(SH110X_BLACK);
		}
		else
		{
			g().setTextColor(SH110X_WHITE);
		}
		g().setCursor(highlight ? 2 : 0, y);
		g().print(left);
		if (right && *right)
		{
			g().setCursor(display::WIDTH - static_cast<int16_t>(strlen(right)) * 6 - (highlight ? 2 : 0), y);
			g().print(right);
		}
		g().setTextColor(SH110X_WHITE);
	}

	void formatWatts(char* out, size_t size, int32_t watts)
	{
		if (watts >= 10000 || watts <= -10000)
		{
			snprintf(out, size, "%.1fkW", watts / 1000.0);
		}
		else
		{
			snprintf(out, size, "%ldW", static_cast<long>(watts));
		}
	}

	void formatDuration(char* out, size_t size, uint32_t minutes)
	{
		snprintf(out, size, "%02lu:%02lu", static_cast<unsigned long>(minutes / 60), static_cast<unsigned long>(minutes % 60));
	}

	// ------------------------------------------------------------------------------------------
	// Status pages
	// ------------------------------------------------------------------------------------------
	void drawOverview()
	{
		const inverter::Snapshot& s = inverter::snapshot();
		char right[24];
		if (!inverter::online() || !s.valid)
		{
			drawRow(0, inverter::online() ? "Waiting for data" : "Inverter offline");
			drawRow(1, inverter::statusText());
			if (inverter::serialNumber()[0])
			{
				drawRow(3, inverter::serialNumber());
			}
			return;
		}

		snprintf(right, sizeof(right), "%.1f%%", s.socTenths / 10.0);
		drawRow(0, inverter::modeName(s.mode), right);

		// SOC bar
		const int16_t barWidth = static_cast<int16_t>(((display::WIDTH - 4) * static_cast<int32_t>(s.socTenths > 1000 ? 1000 : s.socTenths)) / 1000);
		g().drawRect(0, ROW_Y[1], display::WIDTH, 7, SH110X_WHITE);
		g().fillRect(2, ROW_Y[1] + 2, barWidth, 3, SH110X_WHITE);

		formatWatts(right, sizeof(right), abs(s.batteryWatts));
		drawRow(2, s.batteryWatts > 0 ? "Battery out" : s.batteryWatts < 0 ? "Battery in" : "Battery idle", right);
		formatWatts(right, sizeof(right), abs(s.gridWatts));
		drawRow(3, s.gridWatts > 0 ? "Grid import" : s.gridWatts < 0 ? "Grid export" : "Grid", right);

		char solar[12], load[12], line[display::COLUMNS + 1];
		formatWatts(solar, sizeof(solar), s.solarWatts);
		formatWatts(load, sizeof(load), s.loadWatts);
		snprintf(line, sizeof(line), "Sun %s", solar);
		snprintf(right, sizeof(right), "Load %s", load);
		drawRow(4, line, right);
	}

	void drawNetwork()
	{
		char right[24];
		if (net::wifiConnected())
		{
			snprintf(right, sizeof(right), "%ddBm", WiFi.RSSI());
			drawRow(0, "WiFi", right);
			drawRow(1, WiFi.localIP().toString().c_str());
		}
		else
		{
			drawRow(0, "WiFi", "connecting");
		}
		snprintf(right, sizeof(right), "%u client%s", modbustcp::clientCount(), modbustcp::clientCount() == 1 ? "" : "s");
		drawRow(2, "TCP 502", modbustcp::state() == modbustcp::State::gateway ? right : modbustcp::stateName());
		// Ethernet: the inverter's address once it has one, otherwise the link state.
		const IPAddress client = bridge::clientIp();
		drawRow(3, "Inverter", !bridge::started() ? "no Ethernet" : static_cast<uint32_t>(client) ? client.toString().c_str()
												 : bridge::linkUp() ? "link up" : "no link");
		drawRow(4, "Modbus TCP", modbustcp::stateName());
	}

	void drawSystem()
	{
		char right[24];
		drawRow(0, "Firmware", FW_VERSION);
		const uint64_t up = uptimeMs() / 1000;
		snprintf(right, sizeof(right), "%lud %02lu:%02lu", static_cast<unsigned long>(up / 86400),
				 static_cast<unsigned long>((up / 3600) % 24), static_cast<unsigned long>((up / 60) % 60));
		drawRow(1, "Uptime", right);
		if (inverter::online())
		{
			snprintf(right, sizeof(right), "%lu baud", static_cast<unsigned long>(bus::baudRate()));
		}
		else
		{
			snprintf(right, sizeof(right), "searching");
		}
		drawRow(2, "Modbus", right);
		drawRow(3, "SN", inverter::serialNumber()[0] ? inverter::serialNumber() : "-");
		// How much the cache is saving the RS485 link.
		const bus::Stats& st = bus::stats();
		const uint32_t reads = st.transactions + st.cacheHits;
		snprintf(right, sizeof(right), "%lu%% hit", static_cast<unsigned long>(reads ? (st.cacheHits * 100ULL) / reads : 0));
		drawRow(4, "Cache", right);
	}

	// ------------------------------------------------------------------------------------------
	// Menus
	// ------------------------------------------------------------------------------------------
	uint8_t menuCount()
	{
		return menuId == MenuId::main ? MAIN_MENU_COUNT : static_cast<uint8_t>(SETTING_COUNT);
	}

	void settingValueText(uint8_t index, char* out, size_t size)
	{
		const Settings& s = settings::get();
		switch (index)
		{
		case SET_CHARGE_W: formatWatts(out, size, s.chargeWatts); break;
		case SET_CHARGE_TIME: formatDuration(out, size, s.chargeMinutes); break;
		case SET_CHARGE_SOC: snprintf(out, size, "%u%%", s.chargeSoc); break;
		case SET_DISCHARGE_W: formatWatts(out, size, s.dischargeWatts); break;
		case SET_DISCHARGE_TIME: formatDuration(out, size, s.dischargeMinutes); break;
		case SET_DISCHARGE_SOC: snprintf(out, size, "%u%%", s.dischargeSoc); break;
		case SET_MAX_W: formatWatts(out, size, s.maxWatts); break;
		case SET_SCREEN_TIMEOUT:
			if (s.screenTimeoutSeconds == 0) snprintf(out, size, "never");
			else snprintf(out, size, "%us", s.screenTimeoutSeconds);
			break;
		default: out[0] = '\0'; break;
		}
	}

	void drawMenu()
	{
		const uint8_t count = menuCount();
		if (menuIndex < menuTop) menuTop = menuIndex;
		if (menuIndex >= menuTop + ROWS) menuTop = menuIndex - ROWS + 1;
		for (uint8_t row = 0; row < ROWS && menuTop + row < count; row++)
		{
			const uint8_t i = menuTop + row;
			char value[12] = "";
			const char* label;
			if (menuId == MenuId::main)
			{
				label = MAIN_MENU[i].label;
			}
			else
			{
				label = SETTING_LABELS[i];
				settingValueText(i, value, sizeof(value));
			}
			drawRow(row, label, value, i == menuIndex);
		}
	}

	// ------------------------------------------------------------------------------------------
	// Editors
	// ------------------------------------------------------------------------------------------
	void addField(const char* label, FieldKind kind, int32_t value, int32_t min, int32_t max, int32_t step, bool wraps = false)
	{
		if (editor.count >= sizeof(editor.fields) / sizeof(editor.fields[0]))
		{
			return;
		}
		editor.fields[editor.count++] = { label, kind, value < min ? min : (value > max ? max : value), min, max, step, wraps };
	}

	void addDuration(const char* label, uint16_t minutes)
	{
		addField(label, FieldKind::hours, minutes / 60, 0, 23, 1, true);
		addField(nullptr, FieldKind::minutes, minutes % 60, 0, 59, 1, true);
	}

	uint32_t durationMinutes(uint8_t hoursField)
	{
		const uint32_t total = editor.fields[hoursField].value * 60 + editor.fields[hoursField + 1].value;
		return total == 0 ? 1 : total;		// 00:00 would mean "no time at all"
	}

	void openActionEditor(Action action)
	{
		const Settings& s = settings::get();
		const bool charge = action == Action::charge;
		editor = Editor();
		editor.action = action;
		editor.title = charge ? "Force charge" : "Force discharge";
		addField("Power", FieldKind::watts, charge ? s.chargeWatts : s.dischargeWatts, settings::MIN_WATTS, s.maxWatts, 1);
		addDuration("Time", charge ? s.chargeMinutes : s.dischargeMinutes);
		addField(charge ? "Until SOC" : "Down to SOC", FieldKind::percent, charge ? s.chargeSoc : s.dischargeSoc, 0, 100, 1);
		state = State::edit;
	}

	void openSettingEditor(uint8_t index)
	{
		Settings& s = settings::get();
		editor = Editor();
		editor.action = Action::saveSetting;
		editor.settingIndex = index;
		editor.title = SETTING_LABELS[index];
		switch (index)
		{
		case SET_CHARGE_W: addField("Power", FieldKind::watts, s.chargeWatts, settings::MIN_WATTS, s.maxWatts, 1); break;
		case SET_CHARGE_TIME: addDuration("Time", s.chargeMinutes); break;
		case SET_CHARGE_SOC: addField("Until SOC", FieldKind::percent, s.chargeSoc, 0, 100, 1); break;
		case SET_DISCHARGE_W: addField("Power", FieldKind::watts, s.dischargeWatts, settings::MIN_WATTS, s.maxWatts, 1); break;
		case SET_DISCHARGE_TIME: addDuration("Time", s.dischargeMinutes); break;
		case SET_DISCHARGE_SOC: addField("Down to SOC", FieldKind::percent, s.dischargeSoc, 0, 100, 1); break;
		case SET_MAX_W: addField("Max power", FieldKind::watts, s.maxWatts, 100, static_cast<int32_t>(ABSOLUTE_MAX_WATTS), 10); break;
		case SET_SCREEN_TIMEOUT: addField("Off after", FieldKind::seconds, s.screenTimeoutSeconds, 0, 3600, 10); break;
		default: return;
		}
		state = State::edit;
	}

	void fieldText(const Field& f, char* out, size_t size)
	{
		switch (f.kind)
		{
		case FieldKind::watts: snprintf(out, size, "%ldW", static_cast<long>(f.value)); break;
		case FieldKind::hours:
		case FieldKind::minutes: snprintf(out, size, "%02ld", static_cast<long>(f.value)); break;
		case FieldKind::percent: snprintf(out, size, "%ld%%", static_cast<long>(f.value)); break;
		case FieldKind::seconds:
			if (f.value == 0) snprintf(out, size, "never");
			else snprintf(out, size, "%lds", static_cast<long>(f.value));
			break;
		}
	}

	void drawEditor()
	{
		uint8_t row = 0;
		for (uint8_t i = 0; i < editor.count && row < ROWS - 1; row++)
		{
			const int16_t y = ROW_Y[row];
			g().setTextColor(SH110X_WHITE);
			g().setCursor(0, y);
			g().print(editor.fields[i].label);

			// This field plus any that share its row (hours:minutes), right-aligned as a group.
			uint8_t end = i + 1;
			while (end < editor.count && editor.fields[end].label == nullptr)
			{
				end++;
			}
			char texts[3][12];
			int16_t width = 0;
			for (uint8_t j = i; j < end; j++)
			{
				fieldText(editor.fields[j], texts[j - i], sizeof(texts[0]));
				width += static_cast<int16_t>(strlen(texts[j - i])) * 6 + (j > i ? 6 : 0);
			}
			int16_t x = display::WIDTH - width - 2;
			for (uint8_t j = i; j < end; j++)
			{
				if (j > i)
				{
					g().setCursor(x, y);
					g().print(':');
					x += 6;
				}
				const int16_t w = static_cast<int16_t>(strlen(texts[j - i])) * 6;
				if (j == editor.focus)
				{
					g().fillRect(x - 1, y - 1, w + 2, 10, SH110X_WHITE);
					g().setTextColor(SH110X_BLACK);
				}
				g().setCursor(x, y);
				g().print(texts[j - i]);
				g().setTextColor(SH110X_WHITE);
				x += w;
			}
			i = end;
		}
		g().setCursor(0, ROW_Y[ROWS - 1] + 2);
		g().print(editor.action == Action::saveSetting ? "SET save   BACK cancel" : "SET next   BACK cancel");
	}

	void adjustFocused(int direction, uint32_t heldMs)
	{
		Field& f = editor.fields[editor.focus];
		// Hold to accelerate: x1, then x10, then x100 - but never jump more than a tenth of the range.
		int32_t multiplier = heldMs >= 3000 ? 100 : heldMs >= 1500 ? 10 : 1;
		const int32_t range = f.max - f.min;
		while (multiplier > 1 && f.step * multiplier > range / 10)
		{
			multiplier /= 10;
		}
		int32_t next = f.value + direction * f.step * multiplier;
		if (multiplier > 1)
		{
			next = (next / (f.step * multiplier)) * (f.step * multiplier);	// Snap to round numbers
		}
		if (next > f.max) next = f.wraps ? f.min : f.max;
		if (next < f.min) next = f.wraps ? f.max : f.min;
		f.value = next;
	}

	// ------------------------------------------------------------------------------------------
	// Confirm / result
	// ------------------------------------------------------------------------------------------
	void showResult(const char* l0, const char* l1, const char* l2, State returnTo)
	{
		strlcpy(resultLines[0], l0 ? l0 : "", sizeof(resultLines[0]));
		strlcpy(resultLines[1], l1 ? l1 : "", sizeof(resultLines[1]));
		strlcpy(resultLines[2], l2 ? l2 : "", sizeof(resultLines[2]));
		resultShownAt = millis();
		resultReturnTo = returnTo;
		state = State::result;
	}

	void drawConfirm()
	{
		char line[32], watts[12], time[8];
		switch (editor.action)
		{
		case Action::charge:
		case Action::discharge:
			formatWatts(watts, sizeof(watts), editor.fields[0].value);
			formatDuration(time, sizeof(time), durationMinutes(1));
			snprintf(line, sizeof(line), "%s at %s", editor.action == Action::charge ? "Charge" : "Discharge", watts);
			drawRow(0, line);
			snprintf(line, sizeof(line), "for %s (hh:mm)", time);
			drawRow(1, line);
			snprintf(line, sizeof(line), "%s %ld%% SOC", editor.action == Action::charge ? "until" : "down to", static_cast<long>(editor.fields[3].value));
			drawRow(2, line);
			break;
		case Action::stop:
			drawRow(0, "Stop forced charge/");
			drawRow(1, "discharge and return");
			drawRow(2, "to normal mode?");
			break;
		case Action::restart:
			drawRow(0, "Restart device?");
			break;
		default:
			break;
		}
		drawRow(4, "SET go     BACK no");
	}

	void runAction()
	{
		// Draw "Sending" now: the register writes take a couple of seconds.
		g().clearDisplay();
		drawHeader(editor.title);
		drawRow(1, "Sending to inverter");
		drawRow(2, "please wait...");
		display::show();

		if (editor.action == Action::restart)
		{
			delay(200);
			ESP.restart();
		}

		if (!inverter::online())
		{
			showResult("Inverter offline", inverter::statusText(), "", State::status);
			return;
		}

		dispatch::Result result;
		if (editor.action == Action::stop)
		{
			result = dispatch::stop();
		}
		else
		{
			result = dispatch::start(editor.action == Action::charge ? dispatch::Mode::charge : dispatch::Mode::discharge,
									 static_cast<uint32_t>(editor.fields[0].value), static_cast<uint8_t>(editor.fields[3].value),
									 durationMinutes(1) * 60UL);
		}

		if (result.ok)
		{
			showResult(editor.action == Action::stop ? "Normal mode" : editor.action == Action::charge ? "Charging" : "Discharging",
					   editor.action == Action::stop ? "restored" : "started", "", State::status);
		}
		else
		{
			showResult("Failed:", result.reason, "Check RS485 cable", State::status);
		}

		// Ignore anything pressed while we were busy.
		KeyEvent discard;
		while (buttons::next(discard)) {}
	}

	void saveSetting()
	{
		Settings& s = settings::get();
		switch (editor.settingIndex)
		{
		case SET_CHARGE_W: s.chargeWatts = editor.fields[0].value; break;
		case SET_CHARGE_TIME: s.chargeMinutes = durationMinutes(0); break;
		case SET_CHARGE_SOC: s.chargeSoc = editor.fields[0].value; break;
		case SET_DISCHARGE_W: s.dischargeWatts = editor.fields[0].value; break;
		case SET_DISCHARGE_TIME: s.dischargeMinutes = durationMinutes(0); break;
		case SET_DISCHARGE_SOC: s.dischargeSoc = editor.fields[0].value; break;
		case SET_MAX_W: s.maxWatts = editor.fields[0].value; break;
		case SET_SCREEN_TIMEOUT: s.screenTimeoutSeconds = editor.fields[0].value; break;
		default: break;
		}
		settings::save();	// Also re-clamps charge/discharge power under a lowered maximum
		state = State::menu;
	}

	// ------------------------------------------------------------------------------------------
	// Key handling
	// ------------------------------------------------------------------------------------------
	bool isSelect(Key k) { return k == Key::set || k == Key::mid; }

	void onKey(const KeyEvent& e)
	{
		if (safe)
		{
			return;
		}
		switch (state)
		{
		case State::status:
			if (e.repeat) break;
			if (e.key == Key::left) page = (page + PAGE_COUNT - 1) % PAGE_COUNT;
			else if (e.key == Key::right) page = (page + 1) % PAGE_COUNT;
			else if (isSelect(e.key)) { state = State::menu; menuId = MenuId::main; menuIndex = 0; menuTop = 0; }
			else if (e.key == Key::back) display::setAwake(false);
			break;

		case State::menu:
		{
			const uint8_t count = menuCount();
			if (e.key == Key::up) menuIndex = (menuIndex + count - 1) % count;
			else if (e.key == Key::down) menuIndex = (menuIndex + 1) % count;
			else if (e.repeat) break;
			else if (e.key == Key::back || e.key == Key::left)
			{
				if (menuId == MenuId::settings) { menuId = MenuId::main; menuIndex = 3; menuTop = 0; }
				else state = State::status;
			}
			else if (isSelect(e.key) || e.key == Key::right)
			{
				if (menuId == MenuId::main)
				{
					switch (menuIndex)
					{
					case 0: openActionEditor(Action::charge); break;
					case 1: openActionEditor(Action::discharge); break;
					case 2: editor = Editor(); editor.action = Action::stop; editor.title = "Stop"; state = State::confirm; break;
					case 3: menuId = MenuId::settings; menuIndex = 0; menuTop = 0; break;
					}
				}
				else if (menuIndex == SET_RESTART)
				{
					editor = Editor();
					editor.action = Action::restart;
					editor.title = "Restart";
					state = State::confirm;
				}
				else
				{
					openSettingEditor(menuIndex);
				}
			}
			break;
		}

		case State::edit:
			if (e.key == Key::up) adjustFocused(+1, e.heldMs);
			else if (e.key == Key::down) adjustFocused(-1, e.heldMs);
			else if (e.key == Key::left) editor.focus = (editor.focus + editor.count - 1) % editor.count;
			else if (e.key == Key::right) editor.focus = (editor.focus + 1) % editor.count;
			else if (e.repeat) break;
			else if (e.key == Key::back) state = State::menu;
			else if (isSelect(e.key))
			{
				if (editor.action == Action::saveSetting) saveSetting();
				else state = State::confirm;
			}
			break;

		case State::confirm:
			if (e.repeat) break;
			if (isSelect(e.key)) runAction();
			else if (e.key == Key::back || e.key == Key::left)
			{
				state = (editor.action == Action::charge || editor.action == Action::discharge) ? State::edit : State::menu;
			}
			break;

		case State::result:
			if (!e.repeat) state = resultReturnTo;
			break;
		}
		dirty = true;
	}

	void draw()
	{
		g().clearDisplay();
		g().setTextColor(SH110X_WHITE);
		if (safe)
		{
			drawHeader("SAFE MODE");
			drawRow(0, "Repeated crashes:");
			drawRow(1, "WiFi + OTA only.");
			drawRow(2, "Upload a fixed build");
			drawRow(4, net::wifiConnected() ? WiFi.localIP().toString().c_str() : "WiFi connecting");
		}
		else
		{
			switch (state)
			{
			case State::status:
				drawHeader(PAGE_TITLES[page]);
				if (page == 0) drawOverview();
				else if (page == 1) drawNetwork();
				else drawSystem();
				break;
			case State::menu:
				drawHeader(menuId == MenuId::main ? "Menu" : "Settings");
				drawMenu();
				break;
			case State::edit:
				drawHeader(editor.title);
				drawEditor();
				break;
			case State::confirm:
				drawHeader(editor.title);
				drawConfirm();
				break;
			case State::result:
				drawHeader(editor.title);
				drawRow(0, resultLines[0]);
				drawRow(1, resultLines[1]);
				drawRow(2, resultLines[2]);
				break;
			}
		}
		display::show();
		lastDraw = millis();
		dirty = false;
	}
}

namespace ui
{
	void begin(bool safeMode)
	{
		safe = safeMode;
		lastActivity = millis();
		dirty = true;
	}

	void loop()
	{
		const uint32_t now = millis();
		KeyEvent e;
		while (buttons::next(e))
		{
			if (!e.repeat)
			{
				LOGF("Key: %s", buttons::name(e.key));
			}
			lastActivity = now;
			if (!display::awake())
			{
				// The press that wakes the screen does nothing else.
				display::setAwake(true);
				state = State::status;
				page = 0;
				dirty = true;
				while (buttons::next(e)) {}
				break;
			}
			onKey(e);
		}

		if (!display::present() || !display::awake())
		{
			return;
		}

		// Sleep after the timeout, returning to the overview so waking is predictable.
		const uint16_t timeout = settings::get().screenTimeoutSeconds;
		if (timeout && now - lastActivity >= timeout * 1000UL)
		{
			state = State::status;
			page = 0;
			display::setAwake(false);
			return;
		}

		if (state == State::result && now - resultShownAt >= RESULT_SHOW_MS)
		{
			state = resultReturnTo;
			dirty = true;
		}

		if (dirty || now - lastDraw >= STATUS_REDRAW_MS / 2)
		{
			blink = (now / STATUS_REDRAW_MS) % 2;
			draw();
		}
	}
}

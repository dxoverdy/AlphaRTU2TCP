/*
Ui.cpp - the front panel: status pages and the menu.

Navigation is a stack of screens: SET/MID/RIGHT go in, BACK/LEFT come out one level.
Screen kinds:
	status   - the LEFT/RIGHT status pages (Overview, Network, System)
	menu     - a list from one of the menu tables below; the right column shows current values
	edit     - the generic editor: one or more fields (watts, %, time, choice, IP octet...)
	confirm  - "are you sure" before anything is written to the inverter
	result   - a short message that times out back to where it came from
	page     - live pages with their own drawing: active dispatch, faults, clock, help text

Inverter settings (time of use) are read into a working copy when their menu opens, edited
there, then written back as one block and read back to prove they stuck.
*/
#include "Ui.h"

#include <WiFi.h>

#include "config.h"
#include "Alpha.h"
#include "AlphaBus.h"
#include "AlphaText.h"
#include "Buttons.h"
#include <algorithm>

#include "ClockSync.h"
#include "TimeZones.h"
#include "Dispatch.h"
#include "Display.h"
#include "EthBridge.h"
#include "Inverter.h"
#include "Log.h"
#include "ModbusTcp.h"
#include "Net.h"
#include "Scaling.h"
#include "Settings.h"
#include "Timing.h"

namespace
{
	// ==========================================================================================
	// Layout and basic drawing
	// ==========================================================================================
	constexpr int16_t ROW_Y[] = { 12, 22, 32, 42, 52 };
	constexpr uint8_t ROWS = 5;
	constexpr uint8_t COLS = display::COLUMNS;
	constexpr uint32_t REDRAW_MS = 500;
	constexpr uint32_t RESULT_SHOW_MS = 4000;

	Adafruit_SH1106G& g() { return display::gfx(); }
	bool blink = false;

	// Header: title on the left; flags on the right:
	//   * alive   R inverter answering on RS485   W WiFi   E Ethernet link
	//   G gateway (answering Modbus TCP ourselves) / N forwarding to the inverter's own server
	//   digit: Modbus TCP clients connected
	void drawHeader(const char* title)
	{
		g().setTextColor(SH110X_WHITE);
		g().setCursor(0, 0);
		char shortTitle[16];		// 15 characters, so the title never runs into the flags
		strlcpy(shortTitle, title, sizeof(shortTitle));
		g().print(shortTitle);
		const modbustcp::State st = modbustcp::state();
		const uint8_t clients = modbustcp::clientCount();
		char flags[8];
		snprintf(flags, sizeof(flags), "%c%c%c%c%c%c", blink ? '*' : ' ', inverter::online() ? 'R' : ' ',
				 net::wifiConnected() ? 'W' : ' ', bridge::linkUp() ? 'E' : ' ',
				 st == modbustcp::State::forwarded ? 'N' : st == modbustcp::State::gateway ? 'G' : ' ',
				 clients ? static_cast<char>('0' + (clients > 9 ? 9 : clients)) : ' ');
		g().setCursor(display::WIDTH - 6 * 6, 0);
		g().print(flags);
		g().drawFastHLine(0, 9, display::WIDTH, SH110X_WHITE);
	}

	// A row with left- and right-aligned text; inverted when highlighted.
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
		// Shorten the left text if it would run into the right-hand value.
		const size_t rightLen = right ? strlen(right) : 0;
		const size_t room = rightLen ? (COLS > rightLen + 1 ? COLS - rightLen - 1 : 0) : COLS;
		char leftFit[COLS + 1];
		strlcpy(leftFit, left, room + 1 < sizeof(leftFit) ? room + 1 : sizeof(leftFit));
		g().setCursor(highlight ? 2 : 0, y);
		g().print(leftFit);
		if (right && *right)
		{
			g().setCursor(display::WIDTH - static_cast<int16_t>(strlen(right)) * 6 - (highlight ? 2 : 0), y);
			g().print(right);
		}
		g().setTextColor(SH110X_WHITE);
	}

	void drawFooter(const char* text)
	{
		g().setCursor(0, ROW_Y[ROWS - 1] + 2);
		g().print(text);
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

	// ==========================================================================================
	// Screen stack
	// ==========================================================================================
	enum class Kind : uint8_t { status, menu, edit, confirm, result, page, text };
	enum class PageId : uint8_t { none, activeDispatch, faults, clock, help, wifiStatus, wifiJoin };

	struct Menu;

	struct Frame
	{
		Kind kind = Kind::status;
		const Menu* menu = nullptr;
		PageId page = PageId::none;
		uint8_t index = 0;		// Selected row (menus) / status page number
		uint8_t top = 0;		// First visible row (menus, scrolling pages)
	};

	constexpr uint8_t STACK_DEPTH = 8;
	Frame stack[STACK_DEPTH];
	uint8_t depth = 1;			// stack[0] is always the status pages
	bool safe = false;
	bool dirty = true;
	uint32_t lastActivity = 0;
	uint32_t lastDraw = 0;

	Frame& top() { return stack[depth - 1]; }

	void push(const Frame& f)
	{
		if (depth < STACK_DEPTH)
		{
			stack[depth++] = f;
		}
		dirty = true;
	}

	void pop()
	{
		if (depth > 1)
		{
			depth--;
		}
		dirty = true;
	}

	void popTo(Kind kind)		// Pop until the top is of this kind (or only the status pages remain)
	{
		while (depth > 1 && top().kind != kind)
		{
			depth--;
		}
		dirty = true;
	}

	void goHome()
	{
		depth = 1;
		stack[0].index = 0;
		dirty = true;
	}

	// ==========================================================================================
	// Menus
	// ==========================================================================================
	struct Item
	{
		const char* label;
		void (*open)(uint8_t arg);			// What SET does
		uint8_t arg;
		void (*value)(uint8_t arg, char* out, size_t size);	// Right column, or nullptr
	};

	struct Menu
	{
		const char* title;
		const Item* items;
		uint8_t count;
		void (*onEnter)();					// e.g. read the inverter's settings; nullptr if none
		bool (*onLeave)();					// false = don't leave yet (it pushed a confirm)
	};

	void openSub(uint8_t which);		// Defined with the menu tables

	void openMenu(const Menu* m)
	{
		Frame f;
		f.kind = Kind::menu;
		f.menu = m;
		push(f);
		if (m->onEnter)
		{
			m->onEnter();
		}
	}

	void openPage(PageId id)
	{
		Frame f;
		f.kind = Kind::page;
		f.page = id;
		push(f);
	}

	// ==========================================================================================
	// Result and confirm screens
	// ==========================================================================================
	char resultTitle[COLS + 1] = "";
	char resultLines[3][COLS + 1] = {};
	uint32_t resultShownAt = 0;

	void showResult(const char* title, const char* l0, const char* l1 = "", const char* l2 = "")
	{
		strlcpy(resultTitle, title, sizeof(resultTitle));
		strlcpy(resultLines[0], l0 ? l0 : "", sizeof(resultLines[0]));
		strlcpy(resultLines[1], l1 ? l1 : "", sizeof(resultLines[1]));
		strlcpy(resultLines[2], l2 ? l2 : "", sizeof(resultLines[2]));
		resultShownAt = millis();
		Frame f;
		f.kind = Kind::result;
		push(f);
	}

	char confirmTitle[COLS + 1] = "";
	char confirmLines[4][COLS + 1] = {};
	void (*confirmYes)() = nullptr;

	void askConfirm(const char* title, void (*onYes)(), const char* l0, const char* l1 = "", const char* l2 = "", const char* l3 = "")
	{
		strlcpy(confirmTitle, title, sizeof(confirmTitle));
		strlcpy(confirmLines[0], l0, sizeof(confirmLines[0]));
		strlcpy(confirmLines[1], l1, sizeof(confirmLines[1]));
		strlcpy(confirmLines[2], l2, sizeof(confirmLines[2]));
		strlcpy(confirmLines[3], l3, sizeof(confirmLines[3]));
		confirmYes = onYes;
		Frame f;
		f.kind = Kind::confirm;
		push(f);
	}

	// "Working..." straight away, because RS485 writes take a moment.
	void showBusy(const char* title, const char* line)
	{
		g().clearDisplay();
		drawHeader(title);
		drawRow(1, line);
		drawRow(2, "please wait...");
		display::show();
	}

	void discardKeys()
	{
		KeyEvent e;
		while (buttons::next(e)) {}
	}

	// ==========================================================================================
	// The editor
	// ==========================================================================================
	enum class FieldKind : uint8_t { watts, hours, minutes, percent, seconds, choice, number };

	struct Field
	{
		const char* label;		// nullptr: shares the previous field's row
		FieldKind kind;
		int32_t value;
		int32_t min;
		int32_t max;
		int32_t step;
		bool wraps;
		char sep;				// Printed before this field when it shares a row (':' or '-' or '.')
		const char* const* choices;	// FieldKind::choice: value is an index into this
		const char* unit;		// FieldKind::number
	};

	struct Editor
	{
		char title[COLS + 1] = "";
		Field fields[12];
		uint8_t count = 0;
		uint8_t focus = 0;
		const char* footer = "SET save  BACK cancel";
		void (*done)() = nullptr;	// SET on the editor
	};
	Editor editor;

	void newEditor(const char* title, void (*done)(), const char* footer = "SET save  BACK cancel")
	{
		editor = Editor();
		strlcpy(editor.title, title, sizeof(editor.title));
		editor.done = done;
		editor.footer = footer;
	}

	void addField(const char* label, FieldKind kind, int32_t value, int32_t min, int32_t max, int32_t step = 1,
				  bool wraps = false, char sep = ':', const char* const* choices = nullptr, const char* unit = "")
	{
		if (editor.count >= sizeof(editor.fields) / sizeof(editor.fields[0]))
		{
			return;
		}
		editor.fields[editor.count++] = { label, kind, value < min ? min : (value > max ? max : value), min, max, step, wraps, sep,
										  choices, unit };
	}

	void addDuration(const char* label, uint16_t minutes)
	{
		addField(label, FieldKind::hours, minutes / 60, 0, 23, 1, true);
		addField(nullptr, FieldKind::minutes, minutes % 60, 0, 59, 1, true, ':');
	}

	// Two HH:MM times on one row: "HH:MM-HH:MM"
	void addPeriod(const char* label, uint16_t startH, uint16_t startM, uint16_t stopH, uint16_t stopM)
	{
		addField(label, FieldKind::hours, startH, 0, 23, 1, true);
		addField(nullptr, FieldKind::minutes, startM, 0, 59, 1, true, ':');
		addField(nullptr, FieldKind::hours, stopH, 0, 23, 1, true, '-');
		addField(nullptr, FieldKind::minutes, stopM, 0, 59, 1, true, ':');
	}

	void openEditor()
	{
		Frame f;
		f.kind = Kind::edit;
		push(f);
	}

	uint32_t editorDurationMinutes(uint8_t hoursField)
	{
		const uint32_t total = editor.fields[hoursField].value * 60 + editor.fields[hoursField + 1].value;
		return total == 0 ? 1 : total;		// 00:00 would mean no time at all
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
		case FieldKind::choice: snprintf(out, size, "%s", f.choices[f.value]); break;
		case FieldKind::number: snprintf(out, size, "%ld%s", static_cast<long>(f.value), f.unit); break;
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

			// This field plus any that share its row, right-aligned as a group.
			uint8_t end = i + 1;
			while (end < editor.count && editor.fields[end].label == nullptr)
			{
				end++;
			}
			char texts[4][COLS + 1];		// Up to 4 fields share a row (HH:MM-HH:MM, a.b.c.d)
			int16_t width = 0;
			for (uint8_t j = i; j < end && j - i < 4; j++)
			{
				fieldText(editor.fields[j], texts[j - i], sizeof(texts[0]));
				width += static_cast<int16_t>(strlen(texts[j - i])) * 6 + (j > i ? 6 : 0);
			}
			int16_t x = display::WIDTH - width - 2;
			for (uint8_t j = i; j < end && j - i < 4; j++)
			{
				if (j > i)
				{
					g().setCursor(x, y);
					g().print(editor.fields[j].sep);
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
		drawFooter(editor.footer);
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

	// ==========================================================================================
	// Status pages
	// ==========================================================================================
	const char* const PAGE_TITLES[] = { "Overview", "Network", "System" };
	constexpr uint8_t PAGE_COUNT = 3;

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

		const int16_t barWidth = static_cast<int16_t>(((display::WIDTH - 4) * static_cast<int32_t>(s.socTenths > 1000 ? 1000 : s.socTenths)) / 1000);
		g().drawRect(0, ROW_Y[1], display::WIDTH, 7, SH110X_WHITE);
		g().fillRect(2, ROW_Y[1] + 2, barWidth, 3, SH110X_WHITE);

		formatWatts(right, sizeof(right), abs(s.batteryWatts));
		drawRow(2, s.batteryWatts > 0 ? "Battery out" : s.batteryWatts < 0 ? "Battery in" : "Battery idle", right);
		formatWatts(right, sizeof(right), abs(s.gridWatts));
		drawRow(3, s.gridWatts > 0 ? "Grid import" : s.gridWatts < 0 ? "Grid export" : "Grid", right);

		char solar[12], load[12], line[COLS + 1];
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
		drawRow(2, "RS485", right);
		drawRow(3, "SN", inverter::serialNumber()[0] ? inverter::serialNumber() : "-");
		const bus::Stats& st = bus::stats();
		const uint32_t reads = st.transactions + st.cacheHits;
		snprintf(right, sizeof(right), "%lu%% hit", static_cast<unsigned long>(reads ? (st.cacheHits * 100ULL) / reads : 0));
		drawRow(4, "Cache", right);
	}

	// ==========================================================================================
	// Dispatch
	// ==========================================================================================
	enum class Force : uint8_t { charge, discharge };
	Force forceKind = Force::charge;

	void forceConfirmed()
	{
		showBusy(forceKind == Force::charge ? "Force charge" : "Force discharge", "Sending to inverter");
		const dispatch::Result r = dispatch::start(forceKind == Force::charge ? dispatch::Mode::charge : dispatch::Mode::discharge,
												   static_cast<uint32_t>(editor.fields[0].value), static_cast<uint8_t>(editor.fields[3].value),
												   editorDurationMinutes(1) * 60UL);
		popTo(Kind::menu);
		if (r.ok)
		{
			// What was sent becomes the default next time.
			Settings& s = settings::get();
			(forceKind == Force::charge ? s.chargeWatts : s.dischargeWatts) = editor.fields[0].value;
			(forceKind == Force::charge ? s.chargeMinutes : s.dischargeMinutes) = editorDurationMinutes(1);
			(forceKind == Force::charge ? s.chargeSoc : s.dischargeSoc) = editor.fields[3].value;
			settings::save();
		}
		if (r.ok) showResult(editor.title, forceKind == Force::charge ? "Charging" : "Discharging", "started");
		else showResult(editor.title, "Failed:", r.reason, "Check RS485 cable");
		discardKeys();
	}

	void forceEdited()
	{
		char watts[12], time[8], l0[40], l1[40], l2[40];		// askConfirm trims to the screen width
		formatWatts(watts, sizeof(watts), editor.fields[0].value);
		formatDuration(time, sizeof(time), editorDurationMinutes(1));
		snprintf(l0, sizeof(l0), "%s at %s", forceKind == Force::charge ? "Charge" : "Discharge", watts);
		snprintf(l1, sizeof(l1), "for %s (hh:mm)", time);
		snprintf(l2, sizeof(l2), "%s %ld%% SOC", forceKind == Force::charge ? "until" : "down to", static_cast<long>(editor.fields[3].value));
		askConfirm(editor.title, forceConfirmed, l0, l1, l2);
	}

	void openForce(uint8_t arg)
	{
		const Settings& s = settings::get();
		forceKind = static_cast<Force>(arg);
		const bool charge = forceKind == Force::charge;
		newEditor(charge ? "Force charge" : "Force discharge", forceEdited, "SET next  BACK cancel");
		addField("Power", FieldKind::watts, charge ? s.chargeWatts : s.dischargeWatts, settings::MIN_WATTS, static_cast<int32_t>(ABSOLUTE_MAX_WATTS), 100);
		addDuration("Time", charge ? s.chargeMinutes : s.dischargeMinutes);
		addField(charge ? "Until SOC" : "Down to SOC", FieldKind::percent, charge ? s.chargeSoc : s.dischargeSoc, 0, 100);
		openEditor();
	}

	// The other dispatch modes.  AlphaESS don't say which way the power value counts for these.
	// Tested on a SMILE-B3 (2026-12-17, at night): mode 3 with +1000W held discharge at 957W and
	// mode 5 with +500W at 460W - so + is a discharge limit.  Mode 7 and (at night) 6 charged from
	// the grid at full rate, 1 kept the battery idle, 19 ran self-consumption, 4 discharged at the
	// full ~3kW and exported the surplus.  3 follows the house load up to its limit; 5 holds the
	// limit even when the house needs more.  No mode discharges below the backup reserve.
	// With solar (2026-12-19): mode 1's power is its charge limit (0 = never charges); 3 and 5
	// limit charging from solar too; 6 charges at full rate, solar first; 19 never charges and
	// exports all spare solar whatever power is written.
	struct ModeInfo
	{
		uint8_t mode;
		const char* name;
		const char* help1;
		const char* help2;
		int8_t powerSign;		// 0 = takes no power; -1 = charge side; +1 = discharge side
		const char* powerLabel;
	};
	const ModeInfo OTHER_MODES[] = {
		{ 1, "PV-only charging", "Charge from spare", "solar only, up to:", -1, "Max in" },
		{ 3, "Load following", "Self-consumption,", "limited both ways", +1, "Limit" },
		{ 4, "Maximise output", "Battery adds to solar", "for max AC output", 0, nullptr },
		{ 5, "Normal + limit", "Normal mode, battery", "limited both ways", +1, "Limit" },
		{ 6, "Optimise consumptn", "Solar charges first,", "grid tops it up", 0, nullptr },
		{ 7, "Charge from grid", "Charge the battery", "from the grid only", 0, nullptr },
		{ 19, "No battery charge", "Battery powers house,", "spare solar exported", 0, nullptr },
	};
	constexpr uint8_t OTHER_MODE_COUNT = sizeof(OTHER_MODES) / sizeof(OTHER_MODES[0]);
	uint8_t modeChoice = 0;

	void modeConfirmed()
	{
		const ModeInfo& m = OTHER_MODES[modeChoice];
		showBusy(m.name, "Sending to inverter");
		const uint8_t timeField = m.powerSign ? 1 : 0;
		const int32_t watts = m.powerSign ? m.powerSign * editor.fields[0].value : 0;
		const dispatch::Result r = dispatch::startMode(m.mode, watts, 0, editorDurationMinutes(timeField) * 60UL);
		popTo(Kind::menu);
		if (r.ok)
		{
			Settings& s = settings::get();
			if (m.powerSign) s.modeWatts = editor.fields[0].value;
			s.modeMinutes = editorDurationMinutes(timeField);
			settings::save();
		}
		if (r.ok) showResult(m.name, "Started");
		else showResult(m.name, "Failed:", r.reason);
		discardKeys();
	}

	void modeEdited()
	{
		const ModeInfo& m = OTHER_MODES[modeChoice];
		char time[8], l2[COLS + 1];
		formatDuration(time, sizeof(time), editorDurationMinutes(m.powerSign ? 1 : 0));
		if (m.powerSign)
		{
			char watts[12];
			formatWatts(watts, sizeof(watts), editor.fields[0].value);
			snprintf(l2, sizeof(l2), "%s %s, %s", m.powerLabel, watts, time);
		}
		else
		{
			snprintf(l2, sizeof(l2), "for %s (hh:mm)", time);
		}
		askConfirm(m.name, modeConfirmed, m.help1, m.help2, l2);
	}

	void openMode(uint8_t arg)
	{
		modeChoice = arg;
		const ModeInfo& m = OTHER_MODES[arg];
		const Settings& s = settings::get();
		newEditor(m.name, modeEdited, "SET next  BACK cancel");
		if (m.powerSign)
		{
			addField(m.powerLabel, FieldKind::watts, s.modeWatts, settings::MIN_WATTS, static_cast<int32_t>(ABSOLUTE_MAX_WATTS), 100);
		}
		addDuration("Time", s.modeMinutes);
		openEditor();
	}

	void stopConfirmed()
	{
		showBusy("Stop", "Sending to inverter");
		const dispatch::Result r = dispatch::stop();
		popTo(Kind::menu);
		if (r.ok) showResult("Stop", "Normal mode", "restored");
		else showResult("Stop", "Failed:", r.reason);
		discardKeys();
	}

	void openStop(uint8_t)
	{
		askConfirm("Stop", stopConfirmed, "End any dispatch and", "return the inverter", "to normal mode?");
	}

	// Active dispatch page: what the inverter is doing on someone's instructions.
	uint16_t dispatchRegs[alpha::DISPATCH_BLOCK_COUNT] = {};
	bool dispatchRead = false;
	uint32_t pageReadAt = 0;
	bool pageRead = false;

	void drawActiveDispatch()
	{
		if (!pageRead || millis() - pageReadAt > 3000)
		{
			pageRead = true;
			pageReadAt = millis();
			dispatchRead = inverter::online() && bus::read(alpha::DISPATCH_START, alpha::DISPATCH_BLOCK_COUNT, dispatchRegs, false) == ModbusResult::ok;
		}
		if (!dispatchRead)
		{
			drawRow(0, "Can't read inverter");
			return;
		}
		if (dispatchRegs[0] != 1)
		{
			drawRow(0, "No dispatch active:");
			drawRow(1, "normal operation");
			return;
		}
		char line[COLS + 1], value[12];
		drawRow(0, alphatext::dispatchModeName(dispatchRegs[5]));
		const int32_t power = static_cast<int32_t>((static_cast<uint32_t>(dispatchRegs[1]) << 16) | dispatchRegs[2]) - alpha::DISPATCH_POWER_OFFSET;
		formatWatts(value, sizeof(value), abs(power));
		drawRow(1, power < 0 ? "Charge" : power > 0 ? "Discharge" : "Power", value);
		if (dispatchRegs[5] == alpha::DISPATCH_MODE_SOC_CONTROL)
		{
			snprintf(value, sizeof(value), "%.0f%%", dispatchRegs[6] * scaling::factor(scaling::DISPATCH_SOC));
			drawRow(2, "Target SOC", value);
		}
		const uint32_t seconds = (static_cast<uint32_t>(dispatchRegs[7]) << 16) | dispatchRegs[8];
		formatDuration(line, sizeof(line), seconds / 60);
		drawRow(3, "Set for (hh:mm)", line);
		drawFooter("SET stop   BACK");
	}

	// ==========================================================================================
	// Time of use: 0x084F-0x0861 read into a working copy, edited, written back as one block.
	// ==========================================================================================
	constexpr uint16_t TOU_START = 0x084F;
	constexpr uint16_t TOU_COUNT = 19;
	enum TouIndex : uint8_t
	{
		TOU_FLAG = 0, TOU_RESERVE = 1, TOU_DIS1_START_H = 2, TOU_DIS1_STOP_H = 3, TOU_DIS2_START_H = 4, TOU_DIS2_STOP_H = 5,
		TOU_CHARGE_CUT = 6, TOU_CHG1_START_H = 7, TOU_CHG1_STOP_H = 8, TOU_CHG2_START_H = 9, TOU_CHG2_STOP_H = 10,
		TOU_DIS1_START_M = 11, TOU_DIS1_STOP_M = 12, TOU_DIS2_START_M = 13, TOU_DIS2_STOP_M = 14,
		TOU_CHG1_START_M = 15, TOU_CHG1_STOP_M = 16, TOU_CHG2_START_M = 17, TOU_CHG2_STOP_M = 18
	};
	uint16_t tou[TOU_COUNT] = {};
	bool touLoaded = false;
	bool touChanged = false;

	void touLoad()
	{
		showBusy("Time of use", "Reading inverter");
		touLoaded = inverter::online() && bus::read(TOU_START, TOU_COUNT, tou, false) == ModbusResult::ok;
		touChanged = false;
		discardKeys();
	}

	// Period n: 0 = charge 1, 1 = charge 2, 2 = discharge 1, 3 = discharge 2 -> register indexes
	struct PeriodRegs { uint8_t startH, startM, stopH, stopM; const char* name; };
	const PeriodRegs PERIODS[4] = {
		{ TOU_CHG1_START_H, TOU_CHG1_START_M, TOU_CHG1_STOP_H, TOU_CHG1_STOP_M, "Charge 1" },
		{ TOU_CHG2_START_H, TOU_CHG2_START_M, TOU_CHG2_STOP_H, TOU_CHG2_STOP_M, "Charge 2" },
		{ TOU_DIS1_START_H, TOU_DIS1_START_M, TOU_DIS1_STOP_H, TOU_DIS1_STOP_M, "Discharge 1" },
		{ TOU_DIS2_START_H, TOU_DIS2_START_M, TOU_DIS2_STOP_H, TOU_DIS2_STOP_M, "Discharge 2" },
	};

	void touPeriodValue(uint8_t arg, char* out, size_t size)
	{
		if (!touLoaded) { snprintf(out, size, "-"); return; }
		const PeriodRegs& p = PERIODS[arg];
		snprintf(out, size, "%02u:%02u-%02u:%02u", tou[p.startH], tou[p.startM], tou[p.stopH], tou[p.stopM]);
	}

	uint8_t touPeriodChoice = 0;
	void touPeriodEdited()
	{
		const PeriodRegs& p = PERIODS[touPeriodChoice];
		tou[p.startH] = editor.fields[0].value;
		tou[p.startM] = editor.fields[1].value;
		tou[p.stopH] = editor.fields[2].value;
		tou[p.stopM] = editor.fields[3].value;
		touChanged = true;
		pop();
	}

	void openTouPeriod(uint8_t arg)
	{
		if (!touLoaded) return;
		touPeriodChoice = arg;
		const PeriodRegs& p = PERIODS[arg];
		newEditor(p.name, touPeriodEdited, "SET keep  BACK cancel");
		addPeriod("From-to", tou[p.startH], tou[p.startM], tou[p.stopH], tou[p.stopM]);
		openEditor();
	}

	const char* const ON_OFF[] = { "Off", "On" };

	void touFlagValue(uint8_t bit, char* out, size_t size)
	{
		if (!touLoaded) { snprintf(out, size, "-"); return; }
		snprintf(out, size, "%s", (tou[TOU_FLAG] >> bit) & 1 ? "On" : "Off");
	}

	uint8_t touFlagBit = 0;
	void touFlagEdited()
	{
		const uint16_t mask = 1u << touFlagBit;
		tou[TOU_FLAG] = editor.fields[0].value ? (tou[TOU_FLAG] | mask) : (tou[TOU_FLAG] & ~mask);
		touChanged = true;
		pop();
	}

	void openTouFlag(uint8_t bit)
	{
		if (!touLoaded) return;
		touFlagBit = bit;
		newEditor(bit == 0 ? "Charge periods" : "Discharge periods", touFlagEdited, "SET keep  BACK cancel");
		addField("Use periods", FieldKind::choice, (tou[TOU_FLAG] >> bit) & 1, 0, 1, 1, true, ':', ON_OFF);
		openEditor();
	}

	// Percent settings: whole percent on a B3 and a SMILE 5 (the V1.23 list says 0.1%/bit) - see Scaling.cpp.
	int32_t touPercent(uint8_t index)
	{
		return static_cast<int32_t>(tou[index] * scaling::factor(scaling::TOU_SOC) + 0.5f);
	}

	void touPercentValue(uint8_t index, char* out, size_t size)
	{
		if (!touLoaded) { snprintf(out, size, "-"); return; }
		snprintf(out, size, "%ld%%", static_cast<long>(touPercent(index)));
	}

	uint8_t touPercentIndex = 0;
	void touPercentEdited()
	{
		tou[touPercentIndex] = static_cast<uint16_t>(editor.fields[0].value / scaling::factor(scaling::TOU_SOC) + 0.5f);
		touChanged = true;
		pop();
	}

	void openTouPercent(uint8_t index)
	{
		if (!touLoaded) return;
		touPercentIndex = index;
		newEditor(index == TOU_CHARGE_CUT ? "Charge stop SOC" : "Backup reserve", touPercentEdited, "SET keep  BACK cancel");
		addField(index == TOU_CHARGE_CUT ? "Stop at" : "Keep", FieldKind::percent, touPercent(index), index == TOU_CHARGE_CUT ? 10 : 0, 100);
		openEditor();
	}

	// Two writes: the hours (0x084F-0x0859, AlphaESS V1.23) and then the minutes (0x085A-0x0861, found on a
	// SMILE-B3, not in the document).  A B3 also takes all 19 in one write (tested 2026-12-21), but an
	// inverter without the minute registers still gets its hours saved this way.
	constexpr uint16_t TOU_HOURS_COUNT = 11;

	void touSaveConfirmed()
	{
		showBusy("Time of use", "Writing to inverter");
		const bool hours = bus::writeMultiple(TOU_START, tou, TOU_HOURS_COUNT) == ModbusResult::ok;
		const bool minutes = hours &&
							 bus::writeMultiple(TOU_START + TOU_HOURS_COUNT, tou + TOU_HOURS_COUNT, TOU_COUNT - TOU_HOURS_COUNT) == ModbusResult::ok;
		uint16_t back[TOU_COUNT] = {};
		const bool readBack = hours && bus::read(TOU_START, TOU_COUNT, back, false) == ModbusResult::ok;
		const bool hoursSame = readBack && memcmp(back, tou, TOU_HOURS_COUNT * sizeof(uint16_t)) == 0;
		const bool minutesSame = readBack && memcmp(back + TOU_HOURS_COUNT, tou + TOU_HOURS_COUNT,
													(TOU_COUNT - TOU_HOURS_COUNT) * sizeof(uint16_t)) == 0;
		popTo(Kind::menu);
		LOGF("Time of use: hours write %s, minutes write %s, read-back %s", hours ? "ok" : "failed",
			 !hours ? "not sent" : minutes ? "ok" : "failed",
			 !readBack ? "failed" : hoursSame && minutesSame ? "matches" : hoursSame ? "minutes differ" : "differs");
		if (hoursSame && minutesSame)
		{
			touChanged = false;
			showResult("Time of use", "Saved to inverter", "and read back OK");
		}
		else if (hoursSame)
		{
			touChanged = false;
			showResult("Time of use", "Hours saved; minutes", "not kept by this", "inverter");
		}
		else
		{
			showResult("Time of use", hours ? "Written, but read-" : "Write failed", hours ? "back differs" : "", "Check RS485");
		}
		if (readBack)
		{
			memcpy(tou, back, sizeof(tou));		// Show what the inverter really has
		}
		discardKeys();
	}

	void openTouSave(uint8_t)
	{
		if (!touLoaded)
		{
			touLoad();
			return;
		}
		if (!touChanged)
		{
			showResult("Time of use", "Nothing changed");
			return;
		}
		askConfirm("Time of use", touSaveConfirmed, "Write these time-of-", "use settings to the", "inverter?");
	}

	void touSaveValue(uint8_t, char* out, size_t size)
	{
		snprintf(out, size, "%s", !touLoaded ? "retry" : touChanged ? "unsaved" : "");
	}

	void touDiscard()
	{
		touChanged = false;
		popTo(Kind::menu);	// Back to the time-of-use menu
		pop();				// ...and out of it
	}

	bool touLeave()
	{
		if (!touChanged)
		{
			return true;
		}
		askConfirm("Time of use", touDiscard, "Leave without saving", "your changes?", "", "SET discard BACK stay");
		return false;
	}

	// ==========================================================================================
	// Faults and status page (scrolls)
	// ==========================================================================================
	constexpr uint8_t FAULT_LINES = 40;
	char faultText[FAULT_LINES][COLS + 1];
	uint8_t faultCount = 0;
	bool faultsLoaded = false;

	// Adds a line, word-wrapped to 20 columns (the scroll bar uses the last one); continuation
	// lines are indented two spaces.
	void addFaultLine(const char* fmt, ...)
	{
		char text[96];
		va_list args;
		va_start(args, fmt);
		vsnprintf(text, sizeof(text), fmt, args);
		va_end(args);
		constexpr size_t WIDTH = COLS - 1;
		const char* p = text;
		bool first = true;
		do
		{
			if (faultCount >= FAULT_LINES) return;
			const size_t indent = first ? 0 : 2;
			const size_t room = WIDTH - indent;
			size_t take = strlen(p);
			if (take > room)
			{
				take = room;
				while (take > 0 && p[take] != ' ') take--;	// Break at a space if there is one
				if (take == 0) take = room;
			}
			snprintf(faultText[faultCount++], COLS + 1, "%*s%.*s", static_cast<int>(indent), "", static_cast<int>(take), p);
			p += take;
			while (*p == ' ') p++;
			first = false;
		} while (*p);
	}

	uint32_t u32(const uint16_t* r) { return (static_cast<uint32_t>(r[0]) << 16) | r[1]; }

	void addBits(const char* prefix, const char* const* texts, size_t n, uint32_t unknownA, uint32_t unknownB = 0)
	{
		for (size_t i = 0; i < n; i++) addFaultLine("%s%s", prefix, texts[i]);
		if (unknownA) addFaultLine("%sunknown %08lX", prefix, static_cast<unsigned long>(unknownA));
		if (unknownB) addFaultLine("%sunknown %08lX", prefix, static_cast<unsigned long>(unknownB));
	}

	void faultsLoad()
	{
		showBusy("Faults", "Reading inverter");
		faultCount = 0;
		faultsLoaded = false;
		uint16_t sys[2], inv[8], batWF[4], bat[2], work[1], cells[12], invTemp[1];
		if (!inverter::online() || bus::read(0x08D4, 2, sys, false) != ModbusResult::ok || bus::read(0x0436, 8, inv, false) != ModbusResult::ok ||
			bus::read(0x011C, 4, batWF, false) != ModbusResult::ok || bus::read(0x0103, 2, bat, false) != ModbusResult::ok ||
			bus::read(0x0440, 1, work, false) != ModbusResult::ok || bus::read(0x0105, 12, cells, false) != ModbusResult::ok ||
			bus::read(0x0435, 1, invTemp, false) != ModbusResult::ok)
		{
			addFaultLine("Can't read inverter");
			discardKeys();
			return;
		}
		faultsLoaded = true;
		const char* texts[16];
		uint32_t unknownA = 0, unknownB = 0;
		size_t n;
		const uint8_t before = faultCount;
		addFaultLine("");		// Summary line, filled in below

		n = alphatext::systemFaults(u32(&sys[0]), texts, 16, &unknownA);
		addBits("Sys: ", texts, n, unknownA);
		n = alphatext::inverterFaults(u32(&inv[4]), u32(&inv[6]), texts, 16, &unknownA, &unknownB);
		addBits("Inv: ", texts, n, unknownA, unknownB);
		n = alphatext::batteryFaults(u32(&batWF[2]), texts, 16, &unknownA);
		addBits("Bat: ", texts, n, unknownA);
		const uint8_t faults = faultCount - before - 1;
		n = alphatext::inverterWarnings(u32(&inv[0]), u32(&inv[2]), texts, 16, &unknownA, &unknownB);
		addBits("Inv warn: ", texts, n, unknownA, unknownB);
		n = alphatext::batteryWarnings(u32(&batWF[0]), texts, 16, &unknownA);
		addBits("Bat warn: ", texts, n, unknownA);
		const uint8_t warnings = faultCount - before - 1 - faults;
		if (faults == 0 && warnings == 0) snprintf(faultText[before], COLS + 1, "No faults or warnings");
		else
		{
			char summary[48];
			snprintf(summary, sizeof(summary), "%u fault%s, %u warning%s", faults, faults == 1 ? "" : "s", warnings, warnings == 1 ? "" : "s");
			strlcpy(faultText[before], summary, COLS + 1);
		}

		addFaultLine("-- Status --");
		addFaultLine("Mode: %s", alphatext::inverterWorkMode(work[0]));
		addFaultLine("Battery: %s", alphatext::batteryStatus(bat[0]));
		addFaultLine("Relay: %s", alphatext::batteryRelayStatus(bat[1]));
		// 0x0105.. : min-cell pack, cell, volts; max-cell pack, cell, volts; then temperatures
		// Multipliers per inverter model: Scaling.cpp (AlphaRTU2TCP -> Model).
		const float cellV = scaling::factor(scaling::CELL_VOLTS), cellT = scaling::factor(scaling::CELL_TEMP);
		addFaultLine("Inverter temp %.1fC", static_cast<int16_t>(invTemp[0]) * scaling::factor(scaling::INVERTER_TEMP));
		addFaultLine("Cell min %.2fV p%u c%u", cells[2] * cellV, cells[0], cells[1]);
		addFaultLine("Cell max %.2fV p%u c%u", cells[5] * cellV, cells[3], cells[4]);
		addFaultLine("Temp min %.1fC p%u c%u", static_cast<int16_t>(cells[8]) * cellT, cells[6], cells[7]);
		addFaultLine("Temp max %.1fC p%u c%u", static_cast<int16_t>(cells[11]) * cellT, cells[9], cells[10]);
		addFaultLine("-- Raw (hex) --");
		addFaultLine("Sys %08lX", static_cast<unsigned long>(u32(&sys[0])));
		addFaultLine("InvF %08lX %08lX", static_cast<unsigned long>(u32(&inv[4])), static_cast<unsigned long>(u32(&inv[6])));
		addFaultLine("InvW %08lX %08lX", static_cast<unsigned long>(u32(&inv[0])), static_cast<unsigned long>(u32(&inv[2])));
		addFaultLine("BatF %08lX W %08lX", static_cast<unsigned long>(u32(&batWF[2])), static_cast<unsigned long>(u32(&batWF[0])));
		addFaultLine("Status %04X/%04X/%04X", bat[0], bat[1], work[0]);
		discardKeys();
	}

	// Long text pages scroll; shared by faults and help.
	const char* const* textPage = nullptr;		// Help: static lines
	const char* textPageTitle = "";
	uint8_t textPageCount = 0;

	const char* const POWER_CYCLE_HELP[] = {
		"Restart the SMILE-B3",
		"by hand (manual 3.x):",
		"-- Switch off --",
		"1 Backup AC breaker",
		"2 80A battery switch",
		"  on the inverter",
		"3 Each battery: hold",
		"  button till LED off",
		"4 Grid AC breaker",
		"-- Switch on --",
		"1 Grid AC breaker",
		"2 PV isolator",
		"3 Each battery: hold",
		"  button till LED on",
		"4 80A battery switch",
		"5 Backup AC breaker",
		"Emergency: wait 15min",
		"before opening covers",
		"AlphaRTU2TCP restarts",
		"by itself (DB9 power)",
	};

	void drawScrolling(const char* const* lines, uint8_t count, uint8_t topRow)
	{
		for (uint8_t row = 0; row < ROWS && topRow + row < count; row++)
		{
			drawRow(row, lines[topRow + row]);
		}
		if (count > ROWS)		// Scroll position marker on the right edge
		{
			const int16_t h = 50 * ROWS / count;
			const int16_t y = 11 + (50 - h) * topRow / (count - ROWS);
			g().fillRect(display::WIDTH - 2, y, 2, h, SH110X_WHITE);
		}
	}

	// ==========================================================================================
	// Clock page
	// ==========================================================================================
	clocksync::Reading clockReading;
	uint32_t clockReadAt = 0;
	bool clockRead = false;
	char clockStatus[COLS + 1] = "";

	void formatClock(char* out, size_t size, time_t t)
	{
		struct tm tm;
		localtime_r(&t, &tm);
		// % 100u: tells the compiler each part is at most two digits (they always are)
		snprintf(out, size, "%02u/%02u %02u:%02u:%02u", static_cast<unsigned>(tm.tm_mday) % 100u, static_cast<unsigned>(tm.tm_mon + 1) % 100u,
				 static_cast<unsigned>(tm.tm_hour) % 100u, static_cast<unsigned>(tm.tm_min) % 100u, static_cast<unsigned>(tm.tm_sec) % 100u);
	}

	void drawClock()
	{
		if (!clockRead || millis() - clockReadAt >= 2000)
		{
			clockReading = clocksync::read();
			clockRead = true;
			clockReadAt = millis();
		}
		char value[COLS + 1];
		// Between reads, count the seconds on from the last one so the display ticks smoothly.
		const time_t since = static_cast<time_t>((millis() - clockReadAt) / 1000);
		if (clockReading.inverterOk) formatClock(value, sizeof(value), clockReading.inverter + since);
		else snprintf(value, sizeof(value), "can't read");
		drawRow(0, "Inv", value);
		if (clocksync::internetTimeKnown()) formatClock(value, sizeof(value), time(nullptr));
		else snprintf(value, sizeof(value), "waiting for NTP");
		drawRow(1, "Net", value);
		if (clockReading.inverterOk && clockReading.internetOk)
		{
			snprintf(value, sizeof(value), "%+lds", static_cast<long>(clockReading.offsetSeconds));
			drawRow(2, abs(clockReading.offsetSeconds) < 2 ? "In sync" : clockReading.offsetSeconds < 0 ? "Inverter slow" : "Inverter fast", value);
		}
		drawRow(3, clockStatus);
		drawFooter("SET sync   BACK");
	}

	void clockSync()
	{
		showBusy("Clock", "Setting inverter");
		clocksync::Reading after;
		const clocksync::Reading before = clocksync::read();
		const bool ok = clocksync::syncNow(after);
		if (ok) snprintf(clockStatus, sizeof(clockStatus), "Synced (was %+lds)", static_cast<long>(before.offsetSeconds));
		else snprintf(clockStatus, sizeof(clockStatus), clocksync::internetTimeKnown() ? "Sync failed" : "No internet time");
		clockReading = after;
		clockRead = true;
		clockReadAt = millis();
		discardKeys();
	}

	const char* const SYNC_CHOICES[] = { "Off", "1h", "6h", "12h", "24h" };
	const uint8_t SYNC_HOURS[] = { 0, 1, 6, 12, 24 };

	void clockAutoValue(uint8_t, char* out, size_t size)
	{
		const uint8_t h = settings::get().clockSyncHours;
		if (h == 0) snprintf(out, size, "off");
		else snprintf(out, size, "every %uh", h);
	}

	void clockAutoEdited()
	{
		settings::get().clockSyncHours = SYNC_HOURS[editor.fields[0].value];
		settings::save();
		pop();
	}

	void openClockAuto(uint8_t)
	{
		uint8_t index = 0;
		for (uint8_t i = 0; i < sizeof(SYNC_HOURS); i++)
		{
			if (SYNC_HOURS[i] == settings::get().clockSyncHours) index = i;
		}
		newEditor("Auto clock sync", clockAutoEdited);
		addField("Sync", FieldKind::choice, index, 0, 4, 1, true, ':', SYNC_CHOICES);
		openEditor();
	}

	// Time zone: the whole list as one choice field.  The menu shows just the place ("London").
	const char* zoneNames[96];

	void clockZoneValue(uint8_t, char* out, size_t size)
	{
		const char* zone = settings::get().timeZone;
		const char* slash = strrchr(zone, '/');
		snprintf(out, size, "%s", slash ? slash + 1 : zone);
	}

	void clockZoneEdited()
	{
		Settings& s = settings::get();
		strncpy(s.timeZone, zoneNames[editor.fields[0].value], sizeof(s.timeZone) - 1);
		s.timeZone[sizeof(s.timeZone) - 1] = '\0';
		settings::save();
		clocksync::applyTimeZone();
		pop();
	}

	void openClockZone(uint8_t)
	{
		const size_t count = std::min(timezones::count(), sizeof(zoneNames) / sizeof(zoneNames[0]));
		for (size_t i = 0; i < count; i++)
		{
			zoneNames[i] = timezones::name(i);
		}
		const int current = timezones::find(settings::get().timeZone);
		newEditor("Time zone", clockZoneEdited);
		addField("", FieldKind::choice, current < 0 ? 0 : current, 0, static_cast<int32_t>(count) - 1, 1, true, ':', zoneNames);
		openEditor();
	}

	// Inverter model: picks the multipliers for the few registers the panel turns into units.
	const char* const MODEL_NAMES[] = { "SMILE-B3", "SMILE 5", "Other" };

	void modelValue(uint8_t, char* out, size_t size)
	{
		snprintf(out, size, "%s", scaling::modelName(settings::get().inverterModel));
	}

	void modelEdited()
	{
		scaling::selectModel(static_cast<uint8_t>(editor.fields[0].value));
		settings::save();
		pop();
	}

	void openModel(uint8_t)
	{
		newEditor("Inverter model", modelEdited);
		addField("Model", FieldKind::choice, settings::get().inverterModel, 0, scaling::MODEL_COUNT - 1, 1, true, ':', MODEL_NAMES);
		openEditor();
	}

	void scaleValue(uint8_t reg, char* out, size_t size)
	{
		snprintf(out, size, "%s", scaling::FACTOR_TEXTS[scaling::factorIndex(reg)]);
	}

	uint8_t scaleReg = 0;
	void scaleEdited()
	{
		const uint8_t index = static_cast<uint8_t>(editor.fields[0].value);
		if (index != scaling::factorIndex(scaleReg))
		{
			scaling::setFactor(scaleReg, index);		// Switches to Other, keeping the rest
			settings::save();
		}
		pop();
	}

	void openScale(uint8_t reg)
	{
		scaleReg = reg;
		const scaling::RegInfo& r = scaling::info(reg);
		newEditor(r.label, scaleEdited);
		addField(r.addresses, FieldKind::choice, scaling::factorIndex(reg), 0, scaling::FACTOR_COUNT - 1, 1, false, ':', scaling::FACTOR_TEXTS);
		editor.footer = settings::get().inverterModel == scaling::MODEL_OTHER ? "SET save  BACK cancel" : "SET save (-> Other)";
		openEditor();
	}

	// The RS485 command gap belongs to the model too (Scaling.h): SMILE-B3 none, SMILE 5 300ms.
	const char* const GAP_TEXTS[scaling::GAP_COUNT] = { "none", "100ms", "200ms", "300ms", "500ms" };

	void gapValue(uint8_t, char* out, size_t size)
	{
		snprintf(out, size, "%s", GAP_TEXTS[scaling::gapIndex()]);
	}

	void gapEdited()
	{
		const uint8_t index = static_cast<uint8_t>(editor.fields[0].value);
		if (index != scaling::gapIndex())
		{
			scaling::setGap(index);		// Switches to Other, keeping the multipliers
			settings::save();
		}
		pop();
	}

	void openGap(uint8_t)
	{
		newEditor("Command gap", gapEdited);
		addField("RS485", FieldKind::choice, scaling::gapIndex(), 0, scaling::GAP_COUNT - 1, 1, false, ':', GAP_TEXTS);
		editor.footer = settings::get().inverterModel == scaling::MODEL_OTHER ? "SET save  BACK cancel" : "SET save (-> Other)";
		openEditor();
	}

	void openClockPage(uint8_t)
	{
		clockRead = false;
		clockStatus[0] = '\0';
		openPage(PageId::clock);
	}

	// ==========================================================================================
	// AlphaRTU2TCP's own settings
	// ==========================================================================================
	enum SettingIndex : uint8_t
	{
		SET_CHARGE_W, SET_CHARGE_TIME, SET_CHARGE_SOC, SET_DISCHARGE_W, SET_DISCHARGE_TIME, SET_DISCHARGE_SOC,
		SET_SCREEN_TIMEOUT
	};
	const char* const SETTING_TITLES[] = { "Charge power", "Charge time", "Charge to SOC", "Dischg power", "Dischg time",
										   "Dischg to SOC", "Screen off" };

	void settingValue(uint8_t index, char* out, size_t size)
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
		case SET_SCREEN_TIMEOUT:
			if (s.screenTimeoutSeconds == 0) snprintf(out, size, "never");
			else snprintf(out, size, "%us", s.screenTimeoutSeconds);
			break;
		default: out[0] = '\0'; break;
		}
	}

	uint8_t settingChoice = 0;
	void settingEdited()
	{
		Settings& s = settings::get();
		switch (settingChoice)
		{
		case SET_CHARGE_W: s.chargeWatts = editor.fields[0].value; break;
		case SET_CHARGE_TIME: s.chargeMinutes = editorDurationMinutes(0); break;
		case SET_CHARGE_SOC: s.chargeSoc = editor.fields[0].value; break;
		case SET_DISCHARGE_W: s.dischargeWatts = editor.fields[0].value; break;
		case SET_DISCHARGE_TIME: s.dischargeMinutes = editorDurationMinutes(0); break;
		case SET_DISCHARGE_SOC: s.dischargeSoc = editor.fields[0].value; break;
		case SET_SCREEN_TIMEOUT: s.screenTimeoutSeconds = editor.fields[0].value; break;
		default: break;
		}
		settings::save();
		pop();
	}

	void openSetting(uint8_t index)
	{
		Settings& s = settings::get();
		settingChoice = index;
		newEditor(SETTING_TITLES[index], settingEdited);
		switch (index)
		{
		case SET_CHARGE_W: addField("Power", FieldKind::watts, s.chargeWatts, settings::MIN_WATTS, static_cast<int32_t>(ABSOLUTE_MAX_WATTS), 100); break;
		case SET_CHARGE_TIME: addDuration("Time", s.chargeMinutes); break;
		case SET_CHARGE_SOC: addField("Until SOC", FieldKind::percent, s.chargeSoc, 0, 100); break;
		case SET_DISCHARGE_W: addField("Power", FieldKind::watts, s.dischargeWatts, settings::MIN_WATTS, static_cast<int32_t>(ABSOLUTE_MAX_WATTS), 100); break;
		case SET_DISCHARGE_TIME: addDuration("Time", s.dischargeMinutes); break;
		case SET_DISCHARGE_SOC: addField("Down to SOC", FieldKind::percent, s.dischargeSoc, 0, 100); break;
		case SET_SCREEN_TIMEOUT: addField("Off after", FieldKind::seconds, s.screenTimeoutSeconds, 0, 3600, 10); break;
		default: return;
		}
		openEditor();
	}

	void restartConfirmed()
	{
		showBusy("Restart", "Restarting...");
		delay(300);
		ESP.restart();
	}

	void openRestart(uint8_t)
	{
		askConfirm("Restart", restartConfirmed, "Restart AlphaRTU2TCP?", "(not the inverter)", "Back in ~10 seconds");
	}

	void openHelp(uint8_t)
	{
		textPage = POWER_CYCLE_HELP;
		textPageTitle = "Power-cycle";
		textPageCount = sizeof(POWER_CYCLE_HELP) / sizeof(POWER_CYCLE_HELP[0]);
		openPage(PageId::help);
	}

	void openFaults(uint8_t)
	{
		faultsLoad();
		openPage(PageId::faults);
	}

	void openActiveDispatch(uint8_t)
	{
		pageRead = false;
		openPage(PageId::activeDispatch);
	}


	// ==========================================================================================
	// Inverter settings written one at a time (system setup): read on entering the menu,
	// edited, confirmed, written as that register (or 32-bit pair) only, then read back.
	// ==========================================================================================
	struct RegSetting
	{
		const char* title;
		uint16_t reg;
		uint8_t words;				// 1 = u16, 2 = u32 (high word first)
		FieldKind kind;				// watts, percent, choice or number
		int32_t min, max, step;
		const char* const* choices;	// FieldKind::choice
		const char* unit;			// FieldKind::number
		const char* warn1;			// Shown on the confirm screen ("" for none)
		const char* warn2;
	};

	const char* const SYSTEM_MODES[] = { "-", "AC", "DC", "Hybrid" };
	const char* const CT_TYPES[] = { "Grid+PV CT", "Grid CT,PV mtr", "Grid mtr,PV CT", "Grid+PV meter" };

	const RegSetting REG_SETTINGS[] = {
		{ "AC PV size", 0x0803, 2, FieldKind::watts, 0, 50000, 100, nullptr, "", "AC-coupled solar", "(on-grid inverter)" },
		{ "DC PV size", 0x0801, 2, FieldKind::watts, 0, 50000, 100, nullptr, "", "Solar on this", "inverter (hybrid)" },
		{ "Max feed-in", 0x0800, 1, FieldKind::percent, 0, 100, 1, nullptr, "", "Export limit, % of", "PV size (DNO limit)" },
		{ "System mode", 0x0805, 1, FieldKind::choice, 1, 3, 1, SYSTEM_MODES, "", "Must match how it's", "wired. B3: AC" },
		{ "Meter / CT", 0x0806, 1, FieldKind::choice, 0, 3, 1, CT_TYPES, "", "Must match the", "meters/CTs fitted" },
		{ "Grid CT ratio", 0x0001, 1, FieldKind::number, 0, 9999, 1, nullptr, "", "Wrong ratio = wrong", "grid readings" },
		{ "PV CT ratio", 0x0081, 1, FieldKind::number, 0, 9999, 1, nullptr, "", "Wrong ratio = wrong", "PV readings" },
		{ "Battery ready", 0x0807, 1, FieldKind::choice, 0, 1, 1, ON_OFF, "", "AlphaESS 'battery", "ready' flag" },
	};
	constexpr uint8_t REG_SETTING_COUNT = sizeof(REG_SETTINGS) / sizeof(REG_SETTINGS[0]);
	int32_t regValue[REG_SETTING_COUNT] = {};
	bool regOk[REG_SETTING_COUNT] = {};

	bool readRegSetting(uint8_t i)
	{
		const RegSetting& r = REG_SETTINGS[i];
		uint16_t v[2] = {};
		regOk[i] = bus::read(r.reg, r.words, v, false) == ModbusResult::ok;
		regValue[i] = r.words == 2 ? static_cast<int32_t>((static_cast<uint32_t>(v[0]) << 16) | v[1]) : v[0];
		return regOk[i];
	}

	void systemLoad()
	{
		showBusy("System setup", "Reading inverter");
		for (uint8_t i = 0; i < REG_SETTING_COUNT; i++)
		{
			if (inverter::online()) readRegSetting(i);
			else regOk[i] = false;
		}
		discardKeys();
	}

	void regText(uint8_t i, int32_t value, char* out, size_t size)
	{
		const RegSetting& r = REG_SETTINGS[i];
		switch (r.kind)
		{
		case FieldKind::watts: formatWatts(out, size, value); break;
		case FieldKind::percent: snprintf(out, size, "%ld%%", static_cast<long>(value)); break;
		case FieldKind::choice:
			if (value >= r.min && value <= r.max) snprintf(out, size, "%s", r.choices[value]);
			else snprintf(out, size, "?%ld", static_cast<long>(value));
			break;
		default: snprintf(out, size, "%ld%s", static_cast<long>(value), r.unit); break;
		}
	}

	void regSettingValue(uint8_t i, char* out, size_t size)
	{
		if (!regOk[i]) { snprintf(out, size, "-"); return; }
		regText(i, regValue[i], out, size);
	}

	uint8_t regChoice = 0;
	int32_t regNewValue = 0;

	void regConfirmed()
	{
		const RegSetting& r = REG_SETTINGS[regChoice];
		showBusy(r.title, "Writing to inverter");
		ModbusResult w;
		if (r.words == 2)
		{
			const uint16_t v[2] = { static_cast<uint16_t>(static_cast<uint32_t>(regNewValue) >> 16), static_cast<uint16_t>(regNewValue & 0xFFFF) };
			w = bus::writeMultiple(r.reg, v, 2);
		}
		else
		{
			w = bus::writeSingle(r.reg, static_cast<uint16_t>(regNewValue));
		}
		const bool readBack = w == ModbusResult::ok && readRegSetting(regChoice);
		popTo(Kind::menu);
		char now[COLS + 1];
		regText(regChoice, regValue[regChoice], now, sizeof(now));
		LOGF("Setting %s (0x%04X) -> %ld: write %s, now %s", r.title, r.reg, static_cast<long>(regNewValue),
			 w == ModbusResult::ok ? "ok" : modbusResultShort(w), readBack ? now : "unread");
		if (readBack && regValue[regChoice] == regNewValue) showResult(r.title, "Saved, read back:", now);
		else if (w != ModbusResult::ok) showResult(r.title, "Write failed:", modbusResultShort(w));
		else showResult(r.title, "Written, but the", "inverter now has:", readBack ? now : "(can't read)");
		discardKeys();
	}

	void regEdited()
	{
		const RegSetting& r = REG_SETTINGS[regChoice];
		regNewValue = editor.fields[0].value;
		char was[COLS + 1], will[COLS + 1], l0[64];
		regText(regChoice, regValue[regChoice], was, sizeof(was));
		regText(regChoice, regNewValue, will, sizeof(will));
		snprintf(l0, sizeof(l0), "%s -> %s", was, will);
		askConfirm(r.title, regConfirmed, l0, r.warn1, r.warn2);
	}

	void openRegSetting(uint8_t i)
	{
		if (!regOk[i]) { systemLoad(); return; }
		const RegSetting& r = REG_SETTINGS[i];
		regChoice = i;
		newEditor(r.title, regEdited, "SET next  BACK cancel");
		addField(r.title, r.kind, regValue[i], r.min, r.max, r.step, r.kind == FieldKind::choice, ':', r.choices, r.unit);
		openEditor();
	}

	void advancedWarned()
	{
		pop();				// The warning
		openSub(6);			// Advanced system settings
	}

	void openAdvanced(uint8_t)
	{
		askConfirm("Advanced", advancedWarned, "These must match how", "the system is wired.", "Wrong = bad readings", "");
	}

	// ==========================================================================================
	// Inverter network (its LAN port): 0x0808 method, 0x0809-0x080E IP / mask / gateway
	// ==========================================================================================
	uint16_t netRegs[7] = {};		// method, ip hi/lo, mask hi/lo, gateway hi/lo
	bool netLoaded = false;

	void networkLoad()
	{
		showBusy("Inverter LAN", "Reading inverter");
		netLoaded = inverter::online() && bus::read(0x0808, 7, netRegs, false) == ModbusResult::ok;
		discardKeys();
	}

	void formatIp(char* out, size_t size, uint16_t hi, uint16_t lo)
	{
		snprintf(out, size, "%u.%u.%u.%u", hi >> 8, hi & 0xFF, lo >> 8, lo & 0xFF);
	}

	void netValue(uint8_t which, char* out, size_t size)
	{
		if (!netLoaded) { snprintf(out, size, "-"); return; }
		if (which == 0) snprintf(out, size, "%s", netRegs[0] == 0 ? "DHCP" : netRegs[0] == 1 ? "Static" : "?");
		else formatIp(out, size, netRegs[1 + (which - 1) * 2], netRegs[2 + (which - 1) * 2]);
	}

	void networkWritten(const char* title, bool ok)
	{
		uint16_t back[7] = {};
		const bool readBack = ok && bus::read(0x0808, 7, back, false) == ModbusResult::ok;
		const bool same = readBack && memcmp(back, netRegs, sizeof(netRegs)) == 0;
		if (readBack) memcpy(netRegs, back, sizeof(netRegs));
		popTo(Kind::menu);
		LOGF("Inverter LAN: write %s, read-back %s", ok ? "ok" : "failed", same ? "matches" : "differs");
		// A SMILE-B3 takes these but keeps showing (and using) its current settings until its EMS restarts.
		if (same) showResult(title, "Saved and read back.");
		else if (ok) showResult(title, "Written. It shows the", "old values until its", "EMS restarts");
		else showResult(title, "Write failed");
		discardKeys();
	}

	void dhcpConfirmed()
	{
		showBusy("Inverter LAN", "Writing to inverter");
		netRegs[0] = 0;
		networkWritten("Use DHCP", bus::writeSingle(0x0808, 0) == ModbusResult::ok);
	}

	void openUseDhcp(uint8_t)
	{
		if (!netLoaded) { networkLoad(); return; }
		askConfirm("Use DHCP", dhcpConfirmed, "Set the inverter's", "LAN to get its address", "automatically (DHCP)?");
	}

	void staticConfirmed()
	{
		showBusy("Inverter LAN", "Writing to inverter");
		uint16_t v[7];
		v[0] = 1;
		for (uint8_t a = 0; a < 3; a++)
		{
			const Field* f = &editor.fields[a * 4];
			v[1 + a * 2] = static_cast<uint16_t>((f[0].value << 8) | f[1].value);
			v[2 + a * 2] = static_cast<uint16_t>((f[2].value << 8) | f[3].value);
		}
		memcpy(netRegs, v, sizeof(v));
		networkWritten("Static IP", bus::writeMultiple(0x0808, v, 7) == ModbusResult::ok);
	}

	void staticEdited()
	{
		char ip[20], l1[40];
		snprintf(ip, sizeof(ip), "%ld.%ld.%ld.%ld", static_cast<long>(editor.fields[0].value), static_cast<long>(editor.fields[1].value),
				 static_cast<long>(editor.fields[2].value), static_cast<long>(editor.fields[3].value));
		snprintf(l1, sizeof(l1), "IP %s", ip);
		askConfirm("Static IP", staticConfirmed, "Set a fixed address?", l1, "AlphaRTU2TCP's bridge", "needs 192.168.50.x");
	}

	void addIp(const char* label, uint16_t hi, uint16_t lo)
	{
		addField(label, FieldKind::number, hi >> 8, 0, 255, 1, true);
		addField(nullptr, FieldKind::number, hi & 0xFF, 0, 255, 1, true, '.');
		addField(nullptr, FieldKind::number, lo >> 8, 0, 255, 1, true, '.');
		addField(nullptr, FieldKind::number, lo & 0xFF, 0, 255, 1, true, '.');
	}

	void openStatic(uint8_t)
	{
		if (!netLoaded) { networkLoad(); return; }
		newEditor("Static IP", staticEdited, "SET next  BACK cancel");
		addIp("IP", netRegs[1], netRegs[2]);
		addIp("Mask", netRegs[3], netRegs[4]);
		addIp("Gw", netRegs[5], netRegs[6]);
		openEditor();
	}

	// ==========================================================================================
	// Grid code (safety standard), 0x1000.  The trip settings 0x1001-0x101B are read before and
	// after, so the result can say what the inverter changed with it.
	// ==========================================================================================
	constexpr uint16_t SAFETY_START = 0x1000;
	constexpr uint16_t SAFETY_COUNT = 28;
	uint16_t safety[SAFETY_COUNT] = {};
	bool safetyLoaded = false;
	const char* gridNames[48] = {};
	uint8_t gridNameCount = 0;
	uint16_t gridChosen = 0;

	void gridLoad()
	{
		showBusy("Grid code", "Reading inverter");
		safetyLoaded = inverter::online() && bus::read(SAFETY_START, SAFETY_COUNT, safety, false) == ModbusResult::ok;
		discardKeys();
	}

	void gridCurrentValue(uint8_t, char* out, size_t size)
	{
		if (!safetyLoaded) { snprintf(out, size, "-"); return; }
		const char* name = alphatext::gridCodeName(safety[0]);
		if (name) snprintf(out, size, "%s", name);
		else snprintf(out, size, "code %u", safety[0]);
	}

	void gridConfirmed()
	{
		showBusy("Grid code", "Writing to inverter");
		uint16_t before[SAFETY_COUNT];
		memcpy(before, safety, sizeof(before));
		const ModbusResult w = bus::writeSingle(SAFETY_START, gridChosen);
		delay(2000);		// Give the inverter time to load the standard's trip settings
		const bool readBack = w == ModbusResult::ok && bus::read(SAFETY_START, SAFETY_COUNT, safety, false) == ModbusResult::ok;
		uint8_t changed = 0;
		for (uint8_t i = 1; readBack && i < SAFETY_COUNT; i++)
		{
			if (safety[i] != before[i])
			{
				changed++;
				LOGF("Grid code: 0x%04X %u -> %u", SAFETY_START + i, before[i], safety[i]);
			}
		}
		popTo(Kind::menu);
		const char* name = alphatext::gridCodeName(safety[0]);
		char l0[40], l1[40];
		snprintf(l0, sizeof(l0), "Now: %s (%u)", name ? name : "?", safety[0]);
		snprintf(l1, sizeof(l1), "%u trip setting%s changed", changed, changed == 1 ? "" : "s");
		LOGF("Grid code %u -> %u: write %s, %u trip settings changed", before[0], safety[0], w == ModbusResult::ok ? "ok" : "failed", changed);
		if (w != ModbusResult::ok) showResult("Grid code", "Write failed:", modbusResultShort(w));
		else if (!readBack) showResult("Grid code", "Written; can't read", "it back - check");
		else showResult("Grid code", l0, l1, safety[0] == gridChosen ? "" : "NOT what was chosen");
		discardKeys();
	}

	void gridSecondWarning()
	{
		pop();		// The first warning
		char l0[40];
		const char* name = alphatext::gridCodeName(gridChosen);
		snprintf(l0, sizeof(l0), "Change to %s?", name ? name : "?");
		askConfirm("Grid code", gridConfirmed, l0, alphatext::gridCodeDescription(gridChosen), "Last chance: SET to", "write, BACK to stop");
	}

	void gridEdited()
	{
		gridChosen = alphatext::gridCodeAt(static_cast<size_t>(editor.fields[0].value));
		if (gridChosen == safety[0])
		{
			pop();
			return;		// Nothing to do
		}
		askConfirm("WARNING", gridSecondWarning, "The grid code is part", "of your DNO approval.", "Change it only if", "approved.  SET: go on");
	}

	void openGridChoose(uint8_t)
	{
		if (!safetyLoaded) { gridLoad(); return; }
		gridNameCount = 0;
		uint8_t current = 0;
		for (size_t i = 0; i < alphatext::gridCodeCount() && gridNameCount < sizeof(gridNames) / sizeof(gridNames[0]); i++)
		{
			const uint16_t code = alphatext::gridCodeAt(i);
			if (code == safety[0]) current = gridNameCount;
			gridNames[gridNameCount++] = alphatext::gridCodeName(code);
		}
		newEditor("Grid code", gridEdited, "SET next  BACK cancel");
		addField("Standard", FieldKind::choice, current, 0, gridNameCount - 1, 1, true, ':', gridNames);
		openEditor();
	}

	// Trip settings, view only.  Names follow AlphaESS V1.39; on a B3 some values don't look like
	// the documented fields, so they are shown raw.
	const char* const SAFETY_NAMES[SAFETY_COUNT] = {
		"Grid code", "Safety test", "Mode en hi", "Mode en lo", "Start slope", "Phase", "PF x0.01", "VoltW start",
		"VoltW stop", "Bat power", "Inv power", "Ovp x0.1V", "Ovp ms", "Ovp10 x0.1V", "Ovp10 s", "Uvp x0.1V",
		"Uvp ms", "Uvp2 x0.1V", "Uvp2 ms", "Ofp x0.01Hz", "Ofp ms", "Ofp2 x0.01Hz", "Ofp2 ms", "Ufp x0.01Hz",
		"Ufp ms", "Ufp2 x0.01Hz", "Ufp2 ms", "Ovp2 x0.1V" };
	char tripText[SAFETY_COUNT + 1][COLS + 1];
	const char* tripLines[SAFETY_COUNT + 1];

	void openTrips(uint8_t)
	{
		if (!safetyLoaded) gridLoad();
		for (uint8_t i = 0; i < SAFETY_COUNT; i++)
		{
			char name[16];
			strlcpy(name, SAFETY_NAMES[i], sizeof(name));
			char line[40];
			snprintf(line, sizeof(line), "%04X %-12s%u", SAFETY_START + i, name, safety[i]);
			strlcpy(tripText[i], line, COLS + 1);
			tripLines[i] = tripText[i];
		}
		strlcpy(tripText[SAFETY_COUNT], "Raw values, view only", COLS + 1);
		tripLines[SAFETY_COUNT] = tripText[SAFETY_COUNT];
		textPage = tripLines;
		textPageTitle = "Trip settings";
		textPageCount = safetyLoaded ? SAFETY_COUNT + 1 : 0;
		openPage(PageId::help);
	}


	// ==========================================================================================
	// Connections: Ethernet bridge, inverter cloud, Modbus TCP mode, TCP writes
	// ==========================================================================================
	const char* const MTCP_MODES[] = { "Auto", "RS485 only", "Inverter's", "Off" };	// ModbusTcpMode order
	const char* const WRITES[] = { "Read-only", "Allowed" };
	enum ConnIndex : uint8_t { CONN_ETHERNET, CONN_CLOUD, CONN_MODBUS, CONN_WRITES };

	void connValue(uint8_t which, char* out, size_t size)
	{
		const Settings& s = settings::get();
		switch (which)
		{
		case CONN_ETHERNET: snprintf(out, size, "%s", s.ethernet ? "On" : "Off"); break;
		case CONN_CLOUD: snprintf(out, size, "%s", !s.ethernet ? "(no LAN)" : s.cloud ? "On" : "Off"); break;
		case CONN_MODBUS: snprintf(out, size, "%s", MTCP_MODES[s.modbusTcpMode]); break;
		case CONN_WRITES: snprintf(out, size, "%s", WRITES[s.modbusTcpWrites ? 1 : 0]); break;
		default: out[0] = '\0'; break;
		}
	}

	uint8_t connChoice = 0;

	void connRestartNow()
	{
		showBusy("Restart", "Restarting...");
		delay(300);
		ESP.restart();
	}

	void cloudOffConfirmed()
	{
		settings::get().cloud = false;
		settings::save();
		LOGF("Connections: inverter cloud turned off from the panel");
		popTo(Kind::menu);
	}

	void connEdited()
	{
		Settings& s = settings::get();
		const int32_t v = editor.fields[0].value;
		if (connChoice == CONN_CLOUD && v == 0 && s.cloud)
		{
			// A SMILE-B3 stops answering RS485 about 7 minutes after losing the internet
			// (tested 2026-12-18), which takes the panel and the RS485 gateway down with it.
			askConfirm("WARNING", cloudOffConfirmed, "A SMILE-B3 stops its", "RS485 ~7min after it", "loses the internet:", "SET: off anyway");
			return;
		}
		bool needsRestart = false;
		switch (connChoice)
		{
		case CONN_ETHERNET: needsRestart = s.ethernet != (v != 0); s.ethernet = v != 0; break;
		case CONN_CLOUD: s.cloud = v != 0; break;
		case CONN_MODBUS: needsRestart = s.modbusTcpMode != v; s.modbusTcpMode = static_cast<uint8_t>(v); break;
		case CONN_WRITES: s.modbusTcpWrites = v != 0; break;
		default: break;
		}
		settings::save();
		LOGF("Connections changed from the panel");
		pop();
		if (needsRestart)
		{
			askConfirm("Connections", connRestartNow, "Saved. It takes effect", "after a restart.", "Restart now?", "SET yes  BACK later");
		}
	}

	void openConn(uint8_t which)
	{
		const Settings& s = settings::get();
		connChoice = which;
		static const char* const TITLES[] = { "Ethernet bridge", "Inverter cloud", "Modbus TCP", "TCP writes" };
		newEditor(TITLES[which], connEdited);
		switch (which)
		{
		case CONN_ETHERNET: addField("Bridge", FieldKind::choice, s.ethernet, 0, 1, 1, true, ':', ON_OFF); break;
		case CONN_CLOUD: addField("Internet", FieldKind::choice, s.cloud, 0, 1, 1, true, ':', ON_OFF); break;
		case CONN_MODBUS: addField("Serve", FieldKind::choice, s.modbusTcpMode, 0, 3, 1, true, ':', MTCP_MODES); break;
		case CONN_WRITES: addField("Writes", FieldKind::choice, s.modbusTcpWrites, 0, 1, 1, true, ':', WRITES); break;
		default: return;
		}
		openEditor();
	}

	// ==========================================================================================
	// Text editor: UP/DOWN change the character under the cursor (hold to go faster), LEFT/RIGHT
	// move, MID deletes, SET keeps, BACK cancels.  Past the end, UP/DOWN add a character.
	// ==========================================================================================
	const char TEXT_ANY[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
	const char TEXT_HOSTNAME[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";

	struct TextEditor
	{
		char title[COLS + 1] = "";
		char text[65] = "";
		uint8_t max = 0;
		uint8_t cursor = 0;
		const char* chars = TEXT_ANY;
		void (*done)() = nullptr;
	};
	TextEditor textEd;

	void openText(const char* title, const char* initial, uint8_t max, const char* chars, void (*done)())
	{
		textEd = TextEditor();
		strlcpy(textEd.title, title, sizeof(textEd.title));
		textEd.max = max < sizeof(textEd.text) - 1 ? max : sizeof(textEd.text) - 1;
		strlcpy(textEd.text, initial, textEd.max + 1);
		textEd.cursor = static_cast<uint8_t>(strlen(textEd.text));
		textEd.chars = chars;
		textEd.done = done;
		Frame f;
		f.kind = Kind::text;
		push(f);
	}

	void textAdjust(int direction, uint32_t heldMs)
	{
		const size_t len = strlen(textEd.text);
		const int n = static_cast<int>(strlen(textEd.chars));
		if (textEd.cursor >= len)
		{
			if (len >= textEd.max) return;
			textEd.text[len] = textEd.chars[direction > 0 ? 0 : n - 1];		// A new character
			textEd.text[len + 1] = '\0';
			return;
		}
		const char* at = strchr(textEd.chars, textEd.text[textEd.cursor]);
		int index = at ? static_cast<int>(at - textEd.chars) : 0;
		const int step = heldMs >= 3000 ? 10 : heldMs >= 1200 ? 3 : 1;
		index = ((index + direction * step) % n + n) % n;
		textEd.text[textEd.cursor] = textEd.chars[index];
	}

	void textKey(const KeyEvent& e)
	{
		const size_t len = strlen(textEd.text);
		if (e.key == Key::up) textAdjust(+1, e.heldMs);
		else if (e.key == Key::down) textAdjust(-1, e.heldMs);
		else if (e.key == Key::left) { if (textEd.cursor > 0) textEd.cursor--; }
		else if (e.key == Key::right) { if (textEd.cursor < len && textEd.cursor < textEd.max) textEd.cursor++; }
		else if (e.repeat) return;
		else if (e.key == Key::mid)
		{
			if (textEd.cursor < len) memmove(&textEd.text[textEd.cursor], &textEd.text[textEd.cursor + 1], len - textEd.cursor);
			else if (len > 0) { textEd.text[len - 1] = '\0'; textEd.cursor--; }
		}
		else if (e.key == Key::set && textEd.done) textEd.done();
		else if (e.key == Key::back) pop();
	}

	void drawText()
	{
		const size_t len = strlen(textEd.text);
		const uint8_t width = COLS;
		const uint8_t first = textEd.cursor >= width ? textEd.cursor - width + 1 : 0;
		const int16_t y = ROW_Y[0];
		for (uint8_t col = 0; col < width && first + col <= len; col++)
		{
			const uint8_t i = first + col;
			const char c = i < len ? textEd.text[i] : '_';
			const int16_t x = col * 6;
			if (i == textEd.cursor)
			{
				g().fillRect(x, y - 1, 6, 10, SH110X_WHITE);
				g().setTextColor(SH110X_BLACK);
			}
			g().setCursor(x, y);
			g().print(c);
			g().setTextColor(SH110X_WHITE);
		}
		char count[12];
		snprintf(count, sizeof(count), "%u/%u", static_cast<unsigned>(len), textEd.max);
		drawRow(2, "UP/DN char L/R move");
		drawRow(3, "MID delete", count);
		drawFooter("SET keep  BACK cancel");
	}

	// ==========================================================================================
	// WiFi: device name, network and password are edited here, then Connect tries them and goes
	// back to the network in use if they don't work.  Clear forgets the saved network and name.
	// ==========================================================================================
	char wifiName[sizeof(Settings::deviceName)] = "";
	char wifiNet[net::SSID_SIZE] = "";
	char wifiPass[net::PASSWORD_SIZE] = "";
	bool wifiPassEdited = false;

	void wifiLoad()
	{
		strlcpy(wifiName, net::hostname(), sizeof(wifiName));
		strlcpy(wifiNet, net::ssid(), sizeof(wifiNet));
		wifiPass[0] = '\0';
		wifiPassEdited = false;
	}

	enum WifiIndex : uint8_t { WIFI_STATUS, WIFI_NAME, WIFI_NET, WIFI_PASS };

	void wifiValue(uint8_t which, char* out, size_t size)
	{
		switch (which)
		{
		case WIFI_STATUS: snprintf(out, size, "%s", net::wifiConnected() ? "connected" : "down"); break;
		case WIFI_NAME: snprintf(out, size, "%s", wifiName); break;
		case WIFI_NET: snprintf(out, size, "%s", wifiNet); break;
		case WIFI_PASS:
			snprintf(out, size, "%s", !wifiPassEdited ? (strcmp(wifiNet, net::ssid()) == 0 ? "unchanged" : "not set")
										: wifiPass[0] ? "new" : "none");
			break;
		}
	}

	void wifiNameEdited()
	{
		if (!settings::validDeviceName(textEd.text))
		{
			pop();
			showResult("Device name", "Letters, digits and", "- only, not at the", "start or end");
			return;
		}
		strlcpy(wifiName, textEd.text, sizeof(wifiName));
		pop();
	}

	void wifiPassDone()
	{
		strlcpy(wifiPass, textEd.text, sizeof(wifiPass));
		wifiPassEdited = true;
		pop();
	}

	void openWifiPass(uint8_t)
	{
		openText("WiFi password", wifiPassEdited ? wifiPass : "", net::PASSWORD_SIZE - 1, TEXT_ANY, wifiPassDone);
	}

	// A network was chosen: a different, secured network needs its password next.
	void wifiNetChosen(const char* ssid, bool open)
	{
		const bool changed = strcmp(ssid, wifiNet) != 0;
		strlcpy(wifiNet, ssid, sizeof(wifiNet));
		if (changed)
		{
			wifiPass[0] = '\0';
			wifiPassEdited = open;		// An open network needs no password
			if (!open) openWifiPass(0);
		}
	}

	void wifiSsidTyped()
	{
		char typed[net::SSID_SIZE];
		strlcpy(typed, textEd.text, sizeof(typed));
		pop();		// The text editor
		pop();		// The network list
		if (typed[0]) wifiNetChosen(typed, false);
	}

	constexpr uint8_t WIFI_SCAN_MAX = 12;
	net::Network wifiFound[WIFI_SCAN_MAX];
	Item wifiScanItems[WIFI_SCAN_MAX + 1];
	Menu wifiScanMenu = { "Networks", wifiScanItems, 0, nullptr, nullptr };

	void wifiScanValue(uint8_t i, char* out, size_t size)
	{
		snprintf(out, size, "%s%d", wifiFound[i].open ? "open " : "", wifiFound[i].rssi);
	}

	void wifiScanPicked(uint8_t i)
	{
		if (i >= wifiScanMenu.count - 1)
		{
			openText("Network name", "", net::SSID_SIZE - 1, TEXT_ANY, wifiSsidTyped);
			return;
		}
		pop();		// The list
		wifiNetChosen(wifiFound[i].ssid, wifiFound[i].open);
	}

	void openWifiScan(uint8_t)
	{
		showBusy("WiFi", "Looking for networks");
		const uint8_t n = net::scan(wifiFound, WIFI_SCAN_MAX);
		for (uint8_t i = 0; i < n; i++) wifiScanItems[i] = { wifiFound[i].ssid, wifiScanPicked, i, wifiScanValue };
		wifiScanItems[n] = { "Type a name...", wifiScanPicked, n, nullptr };
		wifiScanMenu.count = n + 1;
		discardKeys();
		openMenu(&wifiScanMenu);
	}

	void openWifiName(uint8_t)
	{
		openText("Device name", wifiName, sizeof(wifiName) - 1, TEXT_HOSTNAME, wifiNameEdited);
	}

	void wifiConnectConfirmed()
	{
		pop();
		net::join(wifiName, wifiNet, wifiPassEdited ? wifiPass : nullptr);
		openPage(PageId::wifiJoin);
	}

	void openWifiConnect(uint8_t)
	{
		char l0[48], l1[48], l2[48];		// askConfirm cuts them to the screen width
		snprintf(l0, sizeof(l0), "Join %s", wifiNet);
		snprintf(l1, sizeof(l1), "as %s?", wifiName);
		snprintf(l2, sizeof(l2), "Else back to %s", net::ssid());
		askConfirm("Connect", wifiConnectConfirmed, l0, l1, l2);
	}

	void wifiClearConfirmed()
	{
		pop();
		net::forget();
		wifiLoad();
		showResult("WiFi cleared", "Back to the built-in", net::ssid(), net::hostname());
	}

	void openWifiClear(uint8_t)
	{
		askConfirm("Clear WiFi", wifiClearConfirmed, "Forget the saved", "network and name?", "Back to built-in");
	}

	void openWifiStatus(uint8_t) { openPage(PageId::wifiStatus); }

	void drawWifiStatus()
	{
		char right[COLS + 1];
		drawRow(0, net::ssid(), net::onBuiltIn() ? "built-in" : "saved");
		if (net::wifiConnected())
		{
			drawRow(1, "IP", WiFi.localIP().toString().c_str());
			snprintf(right, sizeof(right), "%ddBm", WiFi.RSSI());
			drawRow(2, "Signal", right);
		}
		else
		{
			drawRow(1, "Not connected");
		}
		drawRow(3, "Name", net::hostname());
	}

	void drawWifiJoin()
	{
		char line[COLS + 1];
		switch (net::joinState())
		{
		case net::Join::trying:
			snprintf(line, sizeof(line), "Joining %s", net::joinSsid());
			drawRow(0, line);
			snprintf(line, sizeof(line), "%lus...", static_cast<unsigned long>(net::joinSeconds()));
			drawRow(1, line);
			break;
		case net::Join::joined:
			snprintf(line, sizeof(line), "Joined %s", net::joinSsid());
			drawRow(0, line);
			drawRow(1, "IP", net::wifiConnected() ? WiFi.localIP().toString().c_str() : "...");
			drawRow(2, "Saved");
			break;
		case net::Join::failed:
			snprintf(line, sizeof(line), "Couldn't join %s", net::joinSsid());
			drawRow(0, line);
			snprintf(line, sizeof(line), "Back to %s", net::ssid());
			drawRow(1, line);
			break;
		default: break;
		}
		drawFooter("BACK done");
	}

	// ==========================================================================================
	// Menu tables
	// ==========================================================================================

	const Item MAIN_ITEMS[] = {
		{ "Dispatch", openSub, 0, nullptr },
		{ "Time of use", openSub, 1, nullptr },
		{ "Faults & status", openFaults, 0, nullptr },
		{ "Clock", openSub, 2, nullptr },
		{ "System setup", openSub, 5, nullptr },
		{ "Inverter LAN", openSub, 7, nullptr },
		{ "Connections", openSub, 9, nullptr },
		{ "WiFi", openSub, 11, nullptr },
		{ "Grid code", openSub, 8, nullptr },
		{ "AlphaRTU2TCP", openSub, 3, nullptr },
	};
	const Menu MAIN_MENU = { "Menu", MAIN_ITEMS, sizeof(MAIN_ITEMS) / sizeof(MAIN_ITEMS[0]), nullptr, nullptr };

	const Item DISPATCH_ITEMS[] = {
		{ "Force charge", openForce, static_cast<uint8_t>(Force::charge), nullptr },
		{ "Force discharge", openForce, static_cast<uint8_t>(Force::discharge), nullptr },
		{ "Other modes", openSub, 4, nullptr },
		{ "Active dispatch", openActiveDispatch, 0, nullptr },
		{ "Stop: normal mode", openStop, 0, nullptr },
	};
	const Menu DISPATCH_MENU = { "Dispatch", DISPATCH_ITEMS, sizeof(DISPATCH_ITEMS) / sizeof(DISPATCH_ITEMS[0]), nullptr, nullptr };

	Item otherModeItems[OTHER_MODE_COUNT];		// Filled from OTHER_MODES at start
	const Menu OTHER_MODES_MENU = { "Other modes", otherModeItems, OTHER_MODE_COUNT, nullptr, nullptr };

	const Item TOU_ITEMS[] = {
		{ "Charge periods", openTouFlag, 0, touFlagValue },
		{ "Chg1", openTouPeriod, 0, touPeriodValue },
		{ "Chg2", openTouPeriod, 1, touPeriodValue },
		{ "Charge stop", openTouPercent, TOU_CHARGE_CUT, touPercentValue },
		{ "Discharge per.", openTouFlag, 1, touFlagValue },
		{ "Dis1", openTouPeriod, 2, touPeriodValue },
		{ "Dis2", openTouPeriod, 3, touPeriodValue },
		{ "Backup reserve", openTouPercent, TOU_RESERVE, touPercentValue },
		{ "Save changes", openTouSave, 0, touSaveValue },
	};
	const Menu TOU_MENU = { "Time of use", TOU_ITEMS, sizeof(TOU_ITEMS) / sizeof(TOU_ITEMS[0]), touLoad, touLeave };

	const Item CLOCK_ITEMS[] = {
		{ "Check & sync now", openClockPage, 0, nullptr },
		{ "Auto sync", openClockAuto, 0, clockAutoValue },
		{ "Time zone", openClockZone, 0, clockZoneValue },
	};
	const Menu CLOCK_MENU = { "Clock", CLOCK_ITEMS, sizeof(CLOCK_ITEMS) / sizeof(CLOCK_ITEMS[0]), nullptr, nullptr };

	const Item DEVICE_ITEMS[] = {
		{ "Model", openModel, 0, modelValue },
		{ "Multipliers", openSub, 10, nullptr },
		{ "Charge power", openSetting, SET_CHARGE_W, settingValue },
		{ "Charge time", openSetting, SET_CHARGE_TIME, settingValue },
		{ "Charge to SOC", openSetting, SET_CHARGE_SOC, settingValue },
		{ "Dischg power", openSetting, SET_DISCHARGE_W, settingValue },
		{ "Dischg time", openSetting, SET_DISCHARGE_TIME, settingValue },
		{ "Dischg to SOC", openSetting, SET_DISCHARGE_SOC, settingValue },
		{ "Screen off", openSetting, SET_SCREEN_TIMEOUT, settingValue },
		{ "Power-cycle help", openHelp, 0, nullptr },
		{ "Restart device", openRestart, 0, nullptr },
	};
	const Menu DEVICE_MENU = { "AlphaRTU2TCP", DEVICE_ITEMS, sizeof(DEVICE_ITEMS) / sizeof(DEVICE_ITEMS[0]), nullptr, nullptr };

	const Item SYSTEM_ITEMS[] = {
		{ "AC PV size", openRegSetting, 0, regSettingValue },
		{ "DC PV size", openRegSetting, 1, regSettingValue },
		{ "Max feed-in", openRegSetting, 2, regSettingValue },
		{ "Advanced...", openAdvanced, 0, nullptr },
	};
	const Menu SYSTEM_MENU = { "System setup", SYSTEM_ITEMS, sizeof(SYSTEM_ITEMS) / sizeof(SYSTEM_ITEMS[0]), systemLoad, nullptr };

	const Item ADVANCED_ITEMS[] = {
		{ "System mode", openRegSetting, 3, regSettingValue },
		{ "Meter/CT", openRegSetting, 4, regSettingValue },
		{ "Grid CT ratio", openRegSetting, 5, regSettingValue },
		{ "PV CT ratio", openRegSetting, 6, regSettingValue },
		{ "Battery ready", openRegSetting, 7, regSettingValue },
	};
	const Menu ADVANCED_MENU = { "Advanced", ADVANCED_ITEMS, sizeof(ADVANCED_ITEMS) / sizeof(ADVANCED_ITEMS[0]), nullptr, nullptr };

	const Item NETWORK_ITEMS[] = {
		{ "Method", openUseDhcp, 0, netValue },
		{ "IP", openStatic, 1, netValue },
		{ "Mask", openStatic, 2, netValue },
		{ "Gw", openStatic, 3, netValue },
		{ "Use DHCP", openUseDhcp, 0, nullptr },
		{ "Set static...", openStatic, 0, nullptr },
	};
	const Menu NETWORK_MENU = { "Inverter LAN", NETWORK_ITEMS, sizeof(NETWORK_ITEMS) / sizeof(NETWORK_ITEMS[0]), networkLoad, nullptr };

	const Item GRID_ITEMS[] = {
		{ "Current", openGridChoose, 0, gridCurrentValue },
		{ "Change standard", openGridChoose, 0, nullptr },
		{ "Trip settings", openTrips, 0, nullptr },
	};
	const Menu GRID_MENU = { "Grid code", GRID_ITEMS, sizeof(GRID_ITEMS) / sizeof(GRID_ITEMS[0]), gridLoad, nullptr };

	const Item CONN_ITEMS[] = {
		{ "Ethernet bridge", openConn, CONN_ETHERNET, connValue },
		{ "Inverter cloud", openConn, CONN_CLOUD, connValue },
		{ "Modbus TCP", openConn, CONN_MODBUS, connValue },
		{ "TCP writes", openConn, CONN_WRITES, connValue },
	};
	const Menu CONN_MENU = { "Connections", CONN_ITEMS, sizeof(CONN_ITEMS) / sizeof(CONN_ITEMS[0]), nullptr, nullptr };

	const Item SCALE_ITEMS[] = {
		{ "Battery SOC", openScale, scaling::BATTERY_SOC, scaleValue },
		{ "Cell volts", openScale, scaling::CELL_VOLTS, scaleValue },
		{ "Cell temp", openScale, scaling::CELL_TEMP, scaleValue },
		{ "Inverter temp", openScale, scaling::INVERTER_TEMP, scaleValue },
		{ "Reserve/stop", openScale, scaling::TOU_SOC, scaleValue },
		{ "Dispatch SOC", openScale, scaling::DISPATCH_SOC, scaleValue },
		{ "Command gap", openGap, 0, gapValue },
	};
	const Menu SCALE_MENU = { "Multipliers", SCALE_ITEMS, sizeof(SCALE_ITEMS) / sizeof(SCALE_ITEMS[0]), nullptr, nullptr };

	const Item WIFI_ITEMS[] = {
		{ "Status", openWifiStatus, WIFI_STATUS, wifiValue },
		{ "Name", openWifiName, WIFI_NAME, wifiValue },
		{ "Network", openWifiScan, WIFI_NET, wifiValue },
		{ "Password", openWifiPass, WIFI_PASS, wifiValue },
		{ "Connect", openWifiConnect, 0, nullptr },
		{ "Clear", openWifiClear, 0, nullptr },
	};
	const Menu WIFI_MENU = { "WiFi", WIFI_ITEMS, sizeof(WIFI_ITEMS) / sizeof(WIFI_ITEMS[0]), wifiLoad, nullptr };

	void openSub(uint8_t which)
	{
		static const Menu* const SUBS[] = { &DISPATCH_MENU, &TOU_MENU, &CLOCK_MENU, &DEVICE_MENU, &OTHER_MODES_MENU,
											&SYSTEM_MENU, &ADVANCED_MENU, &NETWORK_MENU, &GRID_MENU, &CONN_MENU,
											&SCALE_MENU, &WIFI_MENU };
		openMenu(SUBS[which]);
	}

	void drawMenu(Frame& f)
	{
		const Menu& m = *f.menu;
		if (f.index < f.top) f.top = f.index;
		if (f.index >= f.top + ROWS) f.top = f.index - ROWS + 1;
		for (uint8_t row = 0; row < ROWS && f.top + row < m.count; row++)
		{
			const uint8_t i = f.top + row;
			char value[COLS + 1] = "";
			if (m.items[i].value)
			{
				m.items[i].value(m.items[i].arg, value, sizeof(value));
			}
			drawRow(row, m.items[i].label, value, i == f.index);
		}
	}

	// ==========================================================================================
	// Keys
	// ==========================================================================================
	bool isSelect(Key k) { return k == Key::set || k == Key::mid; }
	bool isBack(Key k) { return k == Key::back || k == Key::left; }

	void leaveMenu()
	{
		const Menu* m = top().menu;
		if (m && m->onLeave && !m->onLeave())
		{
			return;		// It asked a question first
		}
		pop();
	}

	void onKey(const KeyEvent& e)
	{
		if (safe)
		{
			return;
		}
		Frame& f = top();
		switch (f.kind)
		{
		case Kind::status:
			if (e.repeat) break;
			if (e.key == Key::left) f.index = (f.index + PAGE_COUNT - 1) % PAGE_COUNT;
			else if (e.key == Key::right) f.index = (f.index + 1) % PAGE_COUNT;
			else if (isSelect(e.key)) openMenu(&MAIN_MENU);
			else if (e.key == Key::back) display::setAwake(false);
			break;

		case Kind::menu:
		{
			const uint8_t count = f.menu->count;
			if (e.key == Key::up) f.index = (f.index + count - 1) % count;
			else if (e.key == Key::down) f.index = (f.index + 1) % count;
			else if (e.repeat) break;
			else if (isBack(e.key)) leaveMenu();
			else if (isSelect(e.key) || e.key == Key::right)
			{
				const Item& item = f.menu->items[f.index];
				item.open(item.arg);
			}
			break;
		}

		case Kind::edit:
			// UP/DOWN move between the fields (as in a menu), LEFT/RIGHT change the one picked
			// (hold to go faster).  Dan, 2026-12-30 (from SofarRTU2TCP): the other way round felt backwards.
			if (e.key == Key::up) editor.focus = (editor.focus + editor.count - 1) % editor.count;
			else if (e.key == Key::down) editor.focus = (editor.focus + 1) % editor.count;
			else if (e.key == Key::right) adjustFocused(+1, e.heldMs);
			else if (e.key == Key::left) adjustFocused(-1, e.heldMs);
			else if (e.repeat) break;
			else if (e.key == Key::back) pop();
			else if (isSelect(e.key) && editor.done) editor.done();
			break;

		case Kind::text:
			textKey(e);
			break;

		case Kind::confirm:
			if (e.repeat) break;
			if (isSelect(e.key) && confirmYes) confirmYes();
			else if (isBack(e.key)) pop();
			break;

		case Kind::result:
			if (!e.repeat) pop();
			break;

		case Kind::page:
			if (e.key == Key::up && f.top > 0) f.top--;
			else if (e.key == Key::down)
			{
				const uint8_t count = f.page == PageId::faults ? faultCount : f.page == PageId::help ? textPageCount : 0;
				if (count > ROWS && f.top < count - ROWS) f.top++;
			}
			else if (e.repeat) break;
			else if (isBack(e.key))
			{
				if (f.page == PageId::wifiJoin) wifiLoad();		// Show what is in use now
				pop();
			}
			else if (isSelect(e.key))
			{
				if (f.page == PageId::clock) clockSync();
				else if (f.page == PageId::faults) { faultsLoad(); f.top = 0; }
				else if (f.page == PageId::activeDispatch && dispatchRegs[0] == 1) openStop(0);
			}
			break;
		}
		dirty = true;
	}

	// ==========================================================================================
	// Drawing
	// ==========================================================================================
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
			display::show();
			return;
		}

		Frame& f = top();
		switch (f.kind)
		{
		case Kind::status:
			drawHeader(PAGE_TITLES[f.index]);
			if (f.index == 0) drawOverview();
			else if (f.index == 1) drawNetwork();
			else drawSystem();
			break;
		case Kind::menu:
			drawHeader(f.menu->title);
			drawMenu(f);
			break;
		case Kind::edit:
			drawHeader(editor.title);
			drawEditor();
			break;
		case Kind::text:
			drawHeader(textEd.title);
			drawText();
			break;
		case Kind::confirm:
			drawHeader(confirmTitle);
			for (uint8_t i = 0; i < 4; i++) drawRow(i, confirmLines[i]);
			drawFooter(confirmLines[3][0] ? "" : "SET yes    BACK no");
			break;
		case Kind::result:
			drawHeader(resultTitle);
			for (uint8_t i = 0; i < 3; i++) drawRow(i, resultLines[i]);
			break;
		case Kind::page:
			switch (f.page)
			{
			case PageId::activeDispatch: drawHeader("Active dispatch"); drawActiveDispatch(); break;
			case PageId::faults:
			{
				drawHeader("Faults & status");
				const char* lines[FAULT_LINES];
				for (uint8_t i = 0; i < faultCount; i++) lines[i] = faultText[i];
				drawScrolling(lines, faultCount, f.top);
				break;
			}
			case PageId::clock: drawHeader("Clock"); drawClock(); break;
			case PageId::help: drawHeader(textPageTitle); drawScrolling(textPage, textPageCount, f.top); break;
			case PageId::wifiStatus: drawHeader("WiFi"); drawWifiStatus(); break;
			case PageId::wifiJoin: drawHeader("Connect"); drawWifiJoin(); break;
			default: break;
			}
			break;
		}
		display::show();
	}
}

namespace ui
{
	uint32_t msSinceKey()
	{
		return millis() - lastActivity;
	}

	void begin(bool safeMode)
	{
		safe = safeMode;
		for (uint8_t i = 0; i < OTHER_MODE_COUNT; i++)
		{
			otherModeItems[i] = { OTHER_MODES[i].name, openMode, i, nullptr };
		}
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
				goHome();
				discardKeys();
				break;
			}
			onKey(e);
		}

		if (!display::present() || !display::awake())
		{
			return;
		}

		// Sleep after the timeout (saves the OLED), back to the overview so waking is predictable.
		// Unsaved time-of-use edits are lost, as if BACK had been pressed.
		const uint16_t timeout = settings::get().screenTimeoutSeconds;
		if (timeout && now - lastActivity >= timeout * 1000UL)
		{
			touChanged = false;
			goHome();
			display::setAwake(false);
			return;
		}

		// millis() again, not now: a key handled above may have run the action and shown its result after
		// now was taken, and "now - resultShownAt" would wrap and hide the result at once.
		if (top().kind == Kind::result && millis() - resultShownAt >= RESULT_SHOW_MS)
		{
			pop();
		}

		if (dirty || now - lastDraw >= REDRAW_MS)
		{
			blink = (now / 1000) % 2;
			draw();
			lastDraw = now;
			dirty = false;
		}
	}
}

/*
main.cpp - plays a scripted tour of key presses through the real src/Ui.cpp and saves each
screen as a frame (PGM) plus an index line: file, how long to show it (ms), still name, caption.

	panel-sim <output folder>
*/
#include <string>
#include <sys/stat.h>

#include "Sim.h"
#include "Settings.h"
#include "Inverter.h"
#include "Ui.h"

namespace sim
{
	void setStart(uint32_t ms);
}

namespace
{
	std::string outDir;
	FILE* indexFile = nullptr;
	int frameCount = 0;
	std::string busyCaption;
	int busyShowMs = 0;

	void writeFrame(const uint8_t* pixels, const char* caption, int showMs, const char* still)
	{
		char name[32];
		snprintf(name, sizeof(name), "frame%03d.pgm", frameCount++);
		FILE* f = fopen((outDir + "/" + name).c_str(), "wb");
		if (!f) { perror(name); exit(1); }
		fprintf(f, "P5\n%d %d\n255\n", sim::W, sim::H);
		for (int i = 0; i < sim::W * sim::H; i++) fputc(pixels[i] ? 255 : 0, f);
		fclose(f);
		fprintf(indexFile, "%s\t%d\t%s\t%s\n", name, showMs, still ? still : "", caption);
	}

	void tick(uint32_t ms)
	{
		for (uint32_t t = 0; t < ms; t += 10)
		{
			sim::nowMs += 10;
			ui::loop();
		}
	}

	void press(Key key, uint32_t settleMs = 200)
	{
		sim::pushKey(key, false, 0);
		tick(settleMs);
	}

	void presses(Key key, int n)
	{
		for (int i = 0; i < n; i++) press(key);
	}

	// Snapshot what the panel is showing now.
	void snap(const char* caption, int showMs = 900, const char* still = nullptr)
	{
		writeFrame(sim::shown, caption, showMs, still);
	}

	// Press a key that starts slow work; keep the "please wait" screen it shows first.
	void pressShowingBusy(Key key, const char* caption)
	{
		busyCaption = caption;
		busyShowMs = 700;
		sim::captureBusy = true;
		press(key);
		sim::captureBusy = false;
	}
}

namespace sim
{
	void onShow()
	{
		if (!captureBusy) return;
		captureBusy = false;
		writeFrame(shown, busyCaption.c_str(), busyShowMs, nullptr);
	}
}

int main(int argc, char** argv)
{
	if (argc < 2) { fprintf(stderr, "usage: %s <output folder>\n", argv[0]); return 2; }
	outDir = argv[1];
	mkdir(outDir.c_str(), 0755);
	indexFile = fopen((outDir + "/index.tsv").c_str(), "w");
	if (!indexFile) { perror("index.tsv"); return 1; }
	setenv("TZ", "UTC0", 1);
	tzset();

	// Up 3 days 4h32m.  Odd on purpose, and ticks are 10ms, so millis() is always odd: Ui.cpp stamps
	// reads with "millis() | 1", and on an even millisecond "millis() - stamp" wraps to ~49.7 days
	// until the next redraw (the clock page then shows a date weeks ahead for half a second).
	sim::nowMs = ((3 * 24 + 4) * 3600 + 32 * 60) * 1000UL + 1;
	sim::setStart(sim::nowMs);
	settings::begin();
	inverter::begin();
	ui::begin(false);
	tick(600);

	// 1. Status pages
	snap("Overview: battery, grid, sun", 2500, "overview");
	press(Key::right); snap("RIGHT: Network page", 2000, "network");
	press(Key::right); snap("RIGHT: System page", 2000);
	press(Key::right);
	press(Key::set); snap("SET: the menu", 2000, "menu");

	// 2. Force charge
	press(Key::set); snap("Dispatch");
	press(Key::set); snap("Force charge: SET opens editor", 1400);
	press(Key::right); snap("LEFT/RIGHT change the power", 600);
	presses(Key::right, 2); snap("LEFT/RIGHT change the power", 900, "force-charge");
	press(Key::down); snap("DOWN: next field (hours)", 900);
	press(Key::right); snap("02:00 -> 03:00", 900);
	press(Key::set); snap("SET: confirm before writing", 2200, "confirm");
	pressShowingBusy(Key::set, "SET: one write to the inverter");
	snap("Charging started", 2000);

	// 3. Other modes, active dispatch
	tick(4200);		// The result times out back to the menu
	presses(Key::down, 2); snap("Other modes");
	press(Key::set); snap("Seven more dispatch modes", 1600);
	press(Key::down); press(Key::set); snap("Load following: limit + time", 1600);
	press(Key::back); press(Key::left); snap("BACK / LEFT go up a level", 900);
	press(Key::down); press(Key::set); snap("Active dispatch: what it's doing", 2200);
	press(Key::left);
	press(Key::left); snap("Back to the menu", 900);

	// 4. Time of use
	press(Key::down); press(Key::set); tick(300);
	snap("Time of use, read from inverter", 2200, "time-of-use");
	press(Key::down); press(Key::set); snap("Chg1 period editor", 1200);
	press(Key::down); snap("DOWN: start minutes", 700);
	presses(Key::right, 5); snap("RIGHT x5: 00:30 -> 00:35", 1100);
	press(Key::set); snap("SET keeps it (not written yet)", 1400);
	presses(Key::up, 2); snap("Save changes: unsaved", 1400);
	press(Key::set); snap("Confirm the write", 2000);
	pressShowingBusy(Key::set, "Writing hours, then minutes");
	snap("Written and read back", 2000);
	press(Key::set); press(Key::left);

	// 5. Faults
	press(Key::down); pressShowingBusy(Key::set, "Faults & status");
	snap("Faults & status", 2000, "faults");
	presses(Key::down, 5); snap("DOWN scrolls", 1400);
	presses(Key::down, 5); snap("Raw values too", 1400);
	press(Key::left);

	// 6. Clock
	press(Key::down); press(Key::set); snap("Clock");
	press(Key::set); tick(800); snap("Inverter clock vs internet time", 1000);
	tick(1000); snap("Inverter clock vs internet time", 1000);
	tick(1000); snap("Inverter 3s slow", 1400, "clock");
	pressShowingBusy(Key::set, "SET: sync the inverter clock");
	tick(300); snap("Synced", 1400);
	tick(1000); snap("Synced", 1200);
	press(Key::left); press(Key::left);

	// 7. System setup, inverter LAN, connections
	press(Key::down); pressShowingBusy(Key::set, "System setup");
	snap("System setup (inverter regs)", 1800);
	press(Key::left);
	press(Key::down); pressShowingBusy(Key::set, "Inverter LAN");
	snap("The inverter's LAN settings", 1800);
	press(Key::left);
	press(Key::down); press(Key::set); snap("Connections", 1800);
	press(Key::down); press(Key::set); snap("Inverter cloud", 900);
	press(Key::left); snap("Choose Off...", 900);
	press(Key::set); snap("...and it warns you first", 2600, "connections-warning");
	press(Key::back); press(Key::back); snap("BACK: nothing changed", 1000);
	press(Key::left);

	// 8. Grid code (past WiFi)
	presses(Key::down, 2); pressShowingBusy(Key::set, "Grid code");
	snap("Grid code", 1400);
	press(Key::set); snap("Pick a standard", 900);
	press(Key::right); snap("Pick a standard", 700);
	press(Key::right); snap("Pick a standard", 900);
	press(Key::left); snap("G98: UK <=16A per phase", 900);
	press(Key::set); snap("Two warnings before any change", 2600, "grid-code-warning");
	press(Key::back); press(Key::back); press(Key::left);

	// 9. WiFi
	press(Key::up); press(Key::set); snap("WiFi: change networks", 1800, "wifi-menu");
	press(Key::set); snap("Status: in use, IP, name", 1800, "wifi-status");
	press(Key::left);
	press(Key::down); press(Key::set); snap("Name: the device name", 1000);
	presses(Key::left, 4); snap("LEFT/RIGHT move, UP/DOWN change", 1600, "wifi-name");
	press(Key::back);
	press(Key::down); pressShowingBusy(Key::set, "Network: scans");
	snap("Networks, strongest first", 2000, "wifi-networks");
	press(Key::down); press(Key::set); snap("Secured: asks for the password", 1400);
	presses(Key::up, 3); snap("Type it with the keys", 900);
	press(Key::right); presses(Key::up, 5); snap("Type it with the keys", 1200, "wifi-password");
	press(Key::set); snap("SET keeps it", 1000);
	presses(Key::down, 2); press(Key::set); snap("Connect: confirm first", 2000, "wifi-connect");
	press(Key::set); tick(2000); snap("Tries for 25s, else goes back", 1400);
	tick(5000); snap("Joined: now it's saved", 2000, "wifi-joined");
	press(Key::back); press(Key::left);

	// 10. AlphaRTU2TCP's own settings, help, home
	presses(Key::down, 2); press(Key::set); snap("AlphaRTU2TCP's own settings", 1800);
	presses(Key::up, 2); snap("Power-cycle help", 900);
	press(Key::set); snap("Power-cycle help", 1400);
	presses(Key::down, 5); snap("DOWN scrolls", 1100);
	presses(Key::down, 5); snap("DOWN scrolls", 1100);
	presses(Key::down, 5); snap("DOWN scrolls", 1100);
	press(Key::left); press(Key::left); press(Key::left);
	tick(500); snap("Home: now force charging", 3000);

	fclose(indexFile);
	fprintf(stderr, "%d frames in %s\n", frameCount, outDir.c_str());
	return 0;
}

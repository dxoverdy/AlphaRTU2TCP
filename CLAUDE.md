# AlphaRTU2TCP - notes for development

Start with README.md for what the device does, the hardware, wiring and flashing.  This file is
the background a developer (or AI assistant) needs that the README doesn't cover.

## Status (2026-12-20)
- Compiles cleanly (`pio run -e esp32`, -Wall -Wextra, no warnings).
- **Bench-tested on a 38-pin DevKitC-style board** (USB power): OLED, all 7 keys (SET/BACK on
  GPIO12/15 with internal pull-ups), WiFi + OTA, W5500 and the Ethernet bridge end to end - a Mac
  on the W5500 got 192.168.50.2 by DHCP and reached the internet through NAT (ping, HTTPS, DNS).
- **Since tested at the inverter:** RS485, the cloud through the bridge, DB9 power via the buck.
  Not yet: a real native-Modbus-TCP inverter.
- Bug found on the bench: NAT was enabled before the Ethernet interface was up and always failed;
  now enabled from `bridge::loop()` (`Bridge: NAT on`).
- One of Dan's 38-pin boards has a faulty 3.3V supply: it brownout-resets as soon as WiFi starts,
  even with a ten-line WiFi sketch and nothing attached.  `reset reason: brownout` looping at
  `WiFi: connecting` with good USB power = suspect the board.
- OTA tested by name (`esp32-ota`) and by IP (`esp32-ota-ip`, `upload_port` in platformio.ini).
- Dan's own addresses and Home Assistant access are in the assistant's private notes, not this repo.
- Remote log: `nc AlphaRTU2TCP.local 23` (src/NetLog.cpp) - history first, then live.  Keep nc's
  input open (an interactive terminal is fine): Arduino's `connected()` treats a half-closed socket
  as gone, so `nc ... < /dev/null` only gets the banner.
- **DB9 power cycling: CLOSED 2026-12-19 as a one-off fault state** (Dan's call).  Night 1 (2026-12-16)
  the EMS cut the DB9 for 5-8s every ~75s until the inverter got online.  Never reproduced: bridge off
  3h20m+, a recreation of night 1's moment, and the original dongle refitted then swapped out again
  (3h32m+) - no cuts.  No AT emulation.  Full write-up and the (unbuilt) hold-up capacitor design:
  docs/issues-encountered.md (diagram docs/holdup.svg).
- Starts are counted in flash by cause (`Start #N since first flash: ...`) and repeated in the
  15-minute `Up ...` log line.
- Home Assistant: package `packages/alphartu2tcp.yaml` (= repo homeassistant/alphartu2tcp.yaml),
  Energy dashboard configured.  Modbus YAML sensors can't belong to a device.
- **2026-12-17, crossover in: cloud online, DB9 cycling stopped**, stable since (starts by cause
  logged).  No native Modbus TCP on the B3 (probed, no answer).  Dispatch survives a gateway
  restart.  125-register reads work.  Time-period minute registers found (0x085A-0x0861).
  Load test: 4 clients, ~175 req/s for 60s, all correct (MODBUS_TCP_MAX_CLIENTS raised 2 -> 4).
- **2026-12-18: "LAN but no internet" (Inverter cloud off) silences the B3's RS485** after ~7 min
  (recovered when the cloud returned).  So offline builds: no W5500 / bridge off.  Cloud-off stays, behind a warning.
- **Inverter's own Modbus TCP is RELAYED by the bus** (AlphaBus: RS485 or TCP to 192.168.50.x:502),
  not NAT port-forwarded - works with the cloud off; panel/dispatch/clock go the same way.  Tested
  against a stand-in server only (no real native-TCP inverter yet).
- **WiFi from the panel** (2026-12-21, `src/Net.cpp`): name/network/password saved in NVS only after a
  successful join (25s trial, else back to the network in use); the secrets.h network stays a permanent
  fallback (taken in turns after 2 minutes down), so a bad entry can't strand the box.  Clear = back to
  DEVICE_NAME on the built-in network.  Live rename uses mdns_hostname_set (ending and restarting OTA's
  mDNS didn't announce the new name).  Tested: wrong password -> back in 29s; rename live and across a
  restart; clear; scan.  Take-turns path tested 2026-12-21 with a phone hotspot (2.4GHz - iPhones need
  Maximise Compatibility; its name has a curly apostrophe, so pick it from the scan): joined and saved, hotspot
  off at 06:27:11, back on the built-in network at 06:29:14 with no restart.
  **Works without WiFi** (a temporary self-test, since removed, 2026-12-21): 20s offline on a network that
  doesn't exist - main loop ran 15,701 times, longest gap 260ms, RS485 kept reading, and a scan while
  offline found 5 networks in 2.8s (scanning needs the connection attempt stopped first - net::scan does
  it).  Nothing at start-up waits for WiFi.  The 30-minute WiFi-down restart only happens if WiFi worked
  since this start and no key was pressed for 5 minutes, so an absent network can't cause restart loops.
- **Web firmware upload** `/api/update` (multipart `firmware`): 1.26MB in 12s; bad login 401.
- RS485 robustness: one retry; drain the line after any failure (a late reply was once paired with
  the next request); circuit breaker after 3 failures with a 0x1000 health check (a B3 ignores
  registers it lacks - those mustn't trip it).
- **Web panel** (2026-12-19, `src/WebPanel.cpp`): http://<box>/ (basic auth `admin` + the OTA
  password from secrets.h - read it into a shell variable, never print it).  An assistant can drive
  it too: `/api/status`, `/api/settings` (GET/POST, e.g. `ethernet=0` + `/api/restart` for tests
  instead of asking Dan to use the keys), `/api/key?k=` to walk the real menus, `/api/screen` to
  see the result.  Inverter settings stay behind the menus on purpose - no direct register API.
- **Clock time zone** (2026-12-19): the AlphaESS cloud sets the inverter to UK local time (BST in
  summer - Dan confirms), so the inverter keeps local time for a chosen zone (setting, `src/TimeZones.cpp`,
  POSIX rules checked against the IANA database 2026-2029); Dan's box is on Europe/London.  The
  Economy 7 periods are NOT shifted automatically - Dan's call, he moves them twice a year.
  First real test: the clocks going forward on 2027-03-28 (watch the log for `daylight saving started`).
- **2026-12-19 solar tests done** (survey, "The same modes with solar"): mode 1's power is the charge
  limit (0 = no charging); 3 and 5 limit both ways; 6 = full-rate charge, solar first; 19 exports all
  spare solar.  House load went negative/huge because readers mixed cache ages: AlphaBus now refreshes
  the power registers as one set (POWER_SET), and HA's load template is clamped at 0.
- The SMILE 5 work (a bare unit: register dump, battery notes) lives outside this repo, in
  ~/Documents/smile5 - not in git.  Don't bring it back in.

## Where it came from
Split out of Alpha2MQTT (github.com/dxoverdy/Alpha2MQTT) in Dec 2026.  Alpha2MQTT stays the MQTT
product (named, scaled values); this project is a thin Modbus TCP gateway + cloud bridge + front
panel, leaving the register map to Modbus TCP clients (e.g. ha-alphaess-modbus for Home Assistant,
which has a SMILE-B3 variant).  Started with fresh git history on purpose (Alpha2MQTT's old
history contains a leaked credential).  Shared code (RS485, OTA, safe mode) is duplicated between
the two repos for now; a shared PlatformIO library is the fix if that starts to hurt.

## Design decisions
- **No MQTT, no register map for clients.**  Modbus TCP clients get raw registers; the firmware
  doesn't publish named values.  Don't grow it into a second Alpha2MQTT.
- **The panel manages the inverter** (Dan, 2026-12-17): like a SMILE5's own display - dispatch
  modes, time of use, system setup, inverter LAN, grid code, faults, clock.  A curated allow-list
  in `src/Ui.cpp`, never a general register editor.  Never offered: Modbus address/baud
  (0x080F/0x0810 - cut our own link), battery MOS 0x012E, 0x1100 reset/restart (4 = factory
  reset; Dan chose no inverter restart), the factory/test block 0x1108-0x1118, EMS DOs.  Settings
  are written one register (or u32 pair) at a time and read back; the blocks that are written
  (dispatch 9, time of use 11 + 8, inverter LAN 0x0808-0x080E) never reach 0x080F/0x0810.
  **Never-write list in `bus::writeMultiple`** (2026-12-21, so TCP clients and the relay too): 0x012E,
  0x080F-0x0810, 0x1100-0x1118 -> exception 02.  EMS DOs 0x08B0/1 are left to the owner.
  Register facts: docs/smile-b3-survey.md; texts/lookups: src/AlphaText.cpp (AlphaESS V1.39).
- **Inverter model / multipliers** (`src/Scaling.cpp`, Dan 2026-12-19): only for the registers the
  firmware itself turns into units (SOC, cell V/T, inverter temp, TOU %, dispatch SOC) - never a general
  register map.  Presets SMILE-B3 and SMILE 5 (SMILE 5 battery ones assumed: no batteries on the tested
  unit); Other starts from the previous model and is per-register.  Users reporting "reads wrong" ->
  add/adjust a preset.
- **AlphaBus** (`src/AlphaBus.cpp`) is the only way to the inverter: panel and every TCP client
  share a register cache (REGISTER_CACHE_SECONDS = 10, matching AlphaESS's own 10s refresh).
  Writes always go through and drop the written registers from the cache.  A write reply must echo
  the start and quantity sent.
- **Pacing / command gap** follows the model (`scaling::commandGapMs`, applied per request in
  AlphaBus): SMILE-B3 none (never needed it), SMILE 5 300ms (AlphaESS V1.23 "> 300ms", NOT measured -
  the SMILE 5 dump ran at 0), Other editable.  Separately every request waits for t3.5 of line silence
  (shared ModbusRtu), discarding stale bytes.
- **Modbus TCP mode `automatic`:** gateway starts at boot (works without the Ethernet bridge);
  when the inverter gets a DHCP lease its own port 502 is probed with a real read; if it answers,
  relay requests to it through AlphaBus (same cache/breaker - NOT a NAT port forward; EthBridge's
  setForwarding is unused); fall back if that later fails.  The probe needs a normal 03 reply.  AlphaESS partner docs list
  the SMILE-B3 as having no native Modbus TCP, so expect gateway mode there.
- **Ethernet** is built on ESP-IDF directly because Arduino's `ETH` always creates a DHCP *client*
  interface.  Needs Arduino core 3.x (pioarduino 55.03.313 / core 3.3.13): core 2.0.17 has no IP
  forwarding or NAPT.
- **Dispatch** (force charge/discharge) is ONE function 0x10 write of nine registers from 0x0880,
  per AlphaESS's *Modbus/Server API Guide* (dispatch, V1.0 EN, 2022-11-11).  SOC = %/0.4 (a B3
  stopped nearer 0.38 in one test, with a lagging SOC register; a 100% target is untested).  A B3 is reported to ignore dispatch values written while dispatch is
  off - always write the whole block.  Reactive power is written as 32000 (its offset zero), NOT the
  guide example's 0 - see the comment in Alpha.h for the evidence.  Tested live on the SMILE-B3
  2026-12-16: 3000W/120s and 1000W/45s charges ran and ended on time; 0 vs 32000 made no difference.
- **W5500 has no auto-MDIX** (WIZnet confirm); nor does the inverter.  Straight cable = no link;
  needs a crossover.
- **Gateway functions:** 03 (max 125 regs, the B3 manages 125 in ~306ms), 06, 10.  **The B3 doesn't
  answer 06**, so `bus::writeSingle` sends a one-register 10 (the gateway still replies as 06).
- **Front panel:** first key press only wakes the screen; buttons sampled by a 10ms esp_timer so
  presses aren't lost while RS485 is busy; settings in NVS (`Settings.cpp`).
- **Pins** (`include/pins.h`) are the same on the 30-pin DevKit V1 and 38-pin DevKitC-style boards
  (both `board = esp32doit-devkit-v1`, no separate build).  SET/BACK are on strapping pins GPIO12/15
  with internal pull-ups (enabled after boot): safe only for plain switches to COM.  Never put a
  pull-up resistor on GPIO12.  Diagrams in `docs/` come from `docs/make_pinouts.py` - keep its pin
  lists in step with pins.h.
- **Power:** inverter DB9 pin 9 (+5.9V, stiff supply) / pin 5 GND -> 1A slow-blow inline fuse -> buck at
  3.3V -> ESP32 3V3 pin.  Don't connect USB at the same time.

- **Contract review (2026-12-21):** three agents argued SMILE 5 / SMILE-B3 / AlphaRTU2TCP from the
  evidence; agreed fixes: health-check buffer MAX_PDU (a late big reply overflowed it), breaker
  health-checks after a failed post-pause test, never-write list, write-echo check, t3.5 frame gap,
  256000 in the baud search, command gap per model, TOU saved as hours then minutes (B3 also takes
  all 19 at once - tested), stop read back (one-register 0x0880=0 tested: the B3 parks the block
  itself within 11s), auto clock sync off for a NEW box (one that saved settings keeps 24h).
  Not done on purpose: SMILE 5-specific panel texts, re-searching baud after long silence (restart
  the box after changing the inverter's baud), unit id checks, write-retry changes.
  Found while testing it live: **every panel result screen vanished at once on real hardware** (the
  loop's `now` was taken before the key ran the action, so `now - resultShownAt` wrapped).  The
  simulator hid it (its clock stands still during an action).  Fixed here, SofarRTU2TCP, AntBmsToCan.

## Gotchas
- **The PlatformIO VS Code extension regenerates the top-level `.gitignore`** and has dropped the
  `include/secrets.h` rule more than once.  `include/.gitignore` also ignores it.  Always check
  staged changes for secrets before committing.
- First pioarduino install can fail with `VCSBaseException ... tool-xtensa-esp-elf-gdb`: delete the
  stray `~/.platformio/packages/xtensa-esp-elf-gdb` folder and build again.
- Changing the partition table (min_spiffs.csv) needs a USB flash; OTA can't change it.

## Testing
No automated tests in the repo yet (worth adding: PlatformIO `native` env + Unity for ModbusRtu,
AlphaBus cache, Dispatch frame).  Earlier checks compiled ModbusRtu/AlphaBus/Dispatch on the host
with a small Arduino/HardwareSerial shim that queues canned RS485 replies.

Testing the Ethernet bridge from a Mac: plug a USB Ethernet adapter straight into the W5500, leave
it on DHCP (expect 192.168.50.2), and check NAT with `ping -b <if> 1.1.1.1` and
`curl --interface <if> https://www.google.com/` so traffic can't leave over the Mac's WiFi.
**Internet Sharing must be off for that adapter**: when it's on, the adapter joins `bridge100`, the
board's DHCP offers never reach macOS's DHCP client, and the Mac sits on 169.254.x.x.  The board's
DHCP server was fine all along - that cost an evening.

**Before any experiment that changes what the gateway returns** (relay tests, stand-in servers,
deliberately silent RS485), pause Home Assistant's polling first (service `modbus.stop`, hub
`alphartu2tcp`; `modbus.reload` to resume - there is no `modbus.restart` in HA 2026.11).  Moving the
box to another inverter counts too: its totals look like meter resets.  Bogus readings poison the
total_increasing energy statistics (a 1-minute relay test added 1.9 million kWh).  To repair:
`utility_meter.calibrate` the daily meters (value before + real change), wait for the 5-minute
statistics to include the jumps, then `recorder/adjust_sum_statistics` by -(jump - real change) at
each jump's 5-minute period - or at the start of its hour if that hour is already compiled, so the
hourly (Energy dashboard) figures stay right.  Check the hourly sums after the next hour compiles.

Panel screenshots/GIF: `tools/panel-sim/build.sh` (compiles the real Ui.cpp on the Mac).

## Next ideas
- Gateway: coalesce adjacent client reads; measure real throughput with HA polling.
- Proper unit tests as above.
- Keep RS485 alive through a broadband outage by briefly dropping the inverter's link (README, Ethernet
  bridge section) - needs a longer internet-off test first.

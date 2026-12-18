# AlphaRTU2TCP
## Modbus TCP, a cloud bridge and a front panel for AlphaESS inverters - from one small box at the inverter

AlphaRTU2TCP sits next to an AlphaESS inverter and needs no cables back to the house:

- **Modbus TCP over WiFi.** The inverter's RS485 (Modbus RTU) port becomes Modbus TCP on port 502, so Home Assistant, evcc, Node-RED or any Modbus client can read and control it over WiFi.  If the inverter already has its own Modbus TCP server, AlphaRTU2TCP finds it and forwards to it instead.
- **Keeps the AlphaESS cloud connected.** An optional W5500 Ethernet module plugs into the inverter's LAN port; AlphaRTU2TCP routes that traffic out over WiFi, so the inverter keeps reporting to AlphaESS (useful for battery warranty) without a network cable.
- **Front panel.** An optional 1.3" OLED and navigation joystick show battery charge, battery / grid / solar / house power and mode, and let you force charge or discharge at the box - handy for inverters such as the SMILE-B3 that have no display of their own.
- **Powered by the inverter** from the DB9 port where AlphaESS's WiFi dongle normally plugs in.
- **Over-the-air firmware updates** after the first USB flash, with a safe mode if a bad build keeps crashing.

The Ethernet bridge, display and buttons are all optional.  The minimum is an ESP32 and an RS485 module.

> **Looking for MQTT?** [Alpha2MQTT](https://github.com/dxoverdy/Alpha2MQTT) is the sister project: it reads the inverter itself and publishes friendly, named, scaled values over MQTT.  AlphaRTU2TCP instead passes Modbus straight through and leaves the register map to tools built for it.  It grew out of Alpha2MQTT and shares its RS485 groundwork.

Developed against a SMILE-B3.  Other AlphaESS models with RS485 Modbus (SMILE5, SMILE-T10, Storion T30, SMILE-B3-PLUS...) should work.  **Not yet tested on hardware - early development.**

---

# Using Modbus TCP
Point your Modbus client at **AlphaRTU2TCP's IP address, port 502, slave / unit id 85**.

**Writing your own integration?** [docs/smile-b3-survey.md](docs/smile-b3-survey.md) has every register as a real SMILE-B3 returns it, where AlphaESS's documents get the scaling wrong, how to calculate house load correctly, and live dispatch tests (including what happens above the 3kW rating).

For Home Assistant, [homeassistant/alphartu2tcp.yaml](homeassistant/alphartu2tcp.yaml) is a tested package: about 40 sensors (power, charge, voltages, frequencies, temperatures, dispatch state), the inverter's own lifetime kWh totals for the Energy dashboard, daily totals, house load and grid current - decoded as in the survey, with entity names matching the Alpha2MQTT dashboards (`sensor.alpha_*`).  For the Energy dashboard use: grid = imported/exported totals with `sensor.alpha_grid_power` as power; solar = `sensor.alpha_system_total_solar_energy`; battery = discharge/charge totals with `sensor.alpha_battery_power` and `sensor.alpha_battery_soc`; home = `sensor.alpha_reimann_load` with `sensor.alpha_load`.  (HA's Modbus integration can't attach YAML sensors to a device; group them with an Area or Label instead.)  [homeassistant/alpha-dashboard.yaml](homeassistant/alpha-dashboard.yaml) is a matching dashboard (power flow, battery gauge, today's charts, energy cards, details) built from Home Assistant's own cards - paste it into a new dashboard's raw configuration editor.  For a full integration with dispatch controls, [ha-alphaess-modbus](https://github.com/ramonvanraaij/ha-alphaess-modbus) provides AlphaESS sensors, dashboards and dispatch automations over Modbus TCP, including a SMILE-B3 variant for that model's different scaling.

How it works:
1. From boot, AlphaRTU2TCP runs its own Modbus TCP server and answers each request over RS485.  This works with or without the Ethernet bridge.
2. Whenever the inverter gets an address on the Ethernet bridge, AlphaRTU2TCP checks whether it answers Modbus TCP itself (with a real register read).  If it does, AlphaRTU2TCP stops its own server and forwards port 502 to the inverter.  If that later stops working, it goes back to answering itself.

The front panel's Network page shows `gateway` (answering over RS485) or `inverter` (forwarded).

**Supported functions:** 03 read holding registers (up to 125 at a time), 06 write single register, 16 write multiple registers.  Others get exception 01.  If the inverter doesn't answer, the client gets exception 0B; while AlphaRTU2TCP is still looking for the inverter, 0A.  **A SMILE-B3 doesn't answer function 06 itself**, so AlphaRTU2TCP sends every single-register write on as a one-register function 16 and replies to your client as function 06 - single writes from Home Assistant and the like just work.

**The RS485 link is slow compared to a network.** Each request takes tens to hundreds of milliseconds, and requests from every client and the front panel are queued one at a time.  To help:
- **Register values are cached for 10 seconds** (AlphaESS's own systems refresh at most every 10s), shared by all clients and the front panel, so asking for the same registers again within 10s costs nothing.  Writes always go to the inverter and clear the written registers from the cache.  `REGISTER_CACHE_SECONDS` in `include/config.h`.
- **Read in blocks and poll every 10s or slower.** One request for 20 registers is far quicker than 20 requests for one.
- **Pacing:** AlphaESS's V1.23 register document asks for more than 300ms between commands.  Many systems don't need it, so it's off by default; if you see sporadic `NO-RSP` errors, set `RS485_MIN_COMMAND_INTERVAL_MS` to 300.

**Security:** anything on your network can use port 502, and writes change inverter settings.  Set `MODBUS_TCP_ALLOW_WRITES` to false for read-only.

# Inverter clock
The inverter's clock drifts (a SMILE-B3 was 4 minutes slow after a few days), and its charge and discharge time periods run on it - so a slow clock can mean minutes of charging at the day rate.  AlphaRTU2TCP gets the time from internet time servers and sets the inverter's clock every 24 hours if it has drifted by 2 seconds or more (how often is a setting: off, 1, 6, 12 or 24 hours).  The clock is kept in UTC, which is what UK time-of-use tariffs use all year; change `CLOCK_TIMEZONE` in `include/config.h` for local time.

# Force charge and discharge
From the front panel (or by writing the registers yourself over Modbus TCP), AlphaRTU2TCP uses the inverter's **dispatch** function, as defined in AlphaESS's *Modbus/Server API Guide* (dispatch, V1.0 EN, 2022-11-11): nine registers written together in one request.

| Register | Meaning | Value |
|---|---|---|
| 0x0880 | Status | 1 = dispatch on, 0 = off |
| 0x0881-0x0882 | Active power (32 bit) | 32000 + watts to discharge, 32000 - watts to charge |
| 0x0883-0x0884 | Reactive power (32 bit) | 32000 (= none; same offset as active power) |
| 0x0885 | Mode | 2 = state of charge control |
| 0x0886 | SOC to stop | SOC / 0.4, so 250 = 100% (measured nearer 0.392%/bit on a SMILE-B3) |
| 0x0887-0x0888 | Time (32 bit) | seconds, after which the inverter takes back control |

Write all nine at once: a SMILE-B3 has been reported to ignore dispatch values written while dispatch is off.  Writing 0 to 0x0880 stops dispatch; when the time runs out the inverter stops by itself and resets the block to `0, 0, 32000, 0, 32000, 0, 0, 0, 0`.

**Reactive power: 32000, not 0.**  The dispatch guide's text and example write 0, but its own register table - and the V1.23 register list - give reactive power the same 32000 offset as active power, and the inverter parks it at 32000 when idle.  So 32000 means "none".  A SMILE-B3 ignores the value (tested: no difference between 0 and 32000, and its meter reports no reactive power), but a model that acts on it would read 0 as a large reactive power request.  If you write dispatch from your own Modbus TCP integration, use 32000.

Tested on a SMILE-B3: 3000W charge for 120s - grid import rose by 3000W, about 2730W reached the battery, and the inverter stopped on time and took back control.

# Front Panel
The panel is for **managing** the inverter - the things a SMILE5's own display and buttons let you do - not just reading numbers.  The screen turns off after 2 minutes without a key press (configurable, to spare the OLED).  **Any key wakes it** - that first press does nothing else, so you can't trigger anything by accident.

| Screen | Keys |
|---|---|
| Status pages | LEFT / RIGHT: Overview, Network, System.  SET or MID: menu.  RST: screen off |
| Menus | UP / DOWN: move.  SET, MID or RIGHT: open.  RST or LEFT: back one level |
| Editing | UP / DOWN: change (hold to speed up, then in jumps of 10 and 100).  LEFT / RIGHT: next field.  SET or MID: accept.  RST: cancel |
| Confirm | SET or MID: go.  RST or LEFT: back |
| Long pages | UP / DOWN: scroll.  SET: refresh or act (see the bottom line).  RST: back |

**Header flags** (top right), e.g. `*RWEG1`: `*` flashes while the firmware runs; `R` the inverter is answering on RS485; `W` WiFi connected; `E` Ethernet link to the inverter's LAN port; `G` gateway mode - AlphaRTU2TCP answers Modbus TCP itself over RS485 (always, on a B3) - or `N` when forwarding to an inverter's own Modbus TCP server; and the number of Modbus TCP clients connected (`1` = e.g. Home Assistant).

**Status pages**
- **Overview:** mode, state of charge with a bar, battery, grid, solar and house load power.
- **Network:** WiFi signal and address, Modbus TCP state and clients, the inverter's Ethernet address.
- **System:** firmware, uptime, RS485 baud rate, inverter serial number, cache hit rate.

**Menu**
- **Dispatch**
  - *Force charge* / *Force discharge*: power (up to 32kW - the inverter holds itself to its own limit, ~3kW on a B3), time (hh:mm), target SOC - pre-filled with what you last sent, confirmed before sending.  Ends by itself once the target is reached.
  - *Other modes*, each on a timer (power and time pre-filled with what you last used): PV-only charging, Load following (with a discharge limit), Maximise output, Normal + limit, Optimise consumption, Charge from grid, No battery charge.
  - *Active dispatch*: what the inverter has been told to do (by the panel, Home Assistant or anything else) - SET stops it.
  - *Stop*: back to normal.
- **Time of use**: read from the inverter when you open it - charge periods on/off, charge periods 1 and 2 (HH:MM-HH:MM), stop-charging SOC, discharge periods on/off, discharge periods 1 and 2, backup reserve.  Change what you like, then *Save changes*: one write, read back to confirm it stuck.  Leaving with unsaved changes asks first.
- **Faults & status**: system, inverter and battery faults and warnings in words (raw values underneath), battery and relay status, working mode, lowest/highest cell voltage and temperature.  SET re-reads.
- **Clock**: the inverter's clock beside internet time, live, and how far apart they are; SET sets the inverter's clock.  *Auto sync*: off, or every 1, 6, 12 or 24 hours.
- **System setup**: AC-coupled PV size, DC PV size (hybrids), max feed-in %.  *Advanced* (behind a warning): system mode AC/DC/hybrid, meter/CT type, grid and PV CT ratios, battery-ready.  Each is written on its own (never as a block - the block also holds the Modbus address) and read back.
- **Inverter LAN**: the inverter's own network settings as it reports them (DHCP or static, IP, mask, gateway).  *Use DHCP* in one step - handy when an installer left a static address that stops the inverter talking to AlphaRTU2TCP's bridge - or set a static address (it must be in 192.168.50.x for the bridge).  On a SMILE-B3 the change is accepted but doesn't take effect while it's running - expect it at the inverter's next restart.
- **Grid code**: the current safety standard (e.g. G99) and the full list from AlphaESS's V1.39 document.  Changing it takes two warning screens - **the grid code is part of your DNO connection approval; change it only when approved** - then it's written, the 27 trip settings are compared before and after, and the result says how many the inverter changed.  *Trip settings* lists them (view only).
- **AlphaRTU2TCP**: force charge/discharge starting values, screen timeout, *Power-cycle help* (below), restart AlphaRTU2TCP.

Not offered, on purpose: the Modbus address and baud rate (changing them cuts AlphaRTU2TCP off), the battery's main switch, factory reset and AlphaESS's factory/test registers, and restarting the inverter over Modbus (AlphaESS document a register for it, but the same register does a factory reset with a different value, and no B3 has been known to support it).

**Restarting a SMILE-B3 by hand** (manual V08, section 3) - also on the panel under *Power-cycle help*:
- **Off:** backup AC breaker off, then the inverter's 80A battery switch off, then hold each battery's button until its LED goes out, then the grid AC breaker off.
- **On:** grid AC breaker on, PV inverter isolator on, hold each battery's button until its LED lights, 80A battery switch on, backup AC breaker on.
- In an emergency, wait 15 minutes before opening any cover.  AlphaRTU2TCP restarts by itself when the DB9 power returns.

# Inverter clock
The inverter's clock drifts (a SMILE-B3 was 4 minutes slow after a few days), and its charge and discharge time periods run on it - so a slow clock can mean minutes of charging at the day rate.  AlphaRTU2TCP gets the time from internet time servers and sets the inverter's clock every 24 hours if it has drifted by 2 seconds or more (how often is a setting: off, 1, 6, 12 or 24 hours).  The clock is kept in UTC, which is what UK time-of-use tariffs use all year; change `CLOCK_TIMEZONE` in `include/config.h` for local time.

# Force charge and discharge
From the front panel (or by writing the registers yourself over Modbus TCP), AlphaRTU2TCP uses the inverter's **dispatch** function, as defined in AlphaESS's *Modbus/Server API Guide* (dispatch, V1.0 EN, 2022-11-11): nine registers written together in one request.

| Register | Meaning | Value |
|---|---|---|
| 0x0880 | Status | 1 = dispatch on, 0 = off |
| 0x0881-0x0882 | Active power (32 bit) | 32000 + watts to discharge, 32000 - watts to charge |
| 0x0883-0x0884 | Reactive power (32 bit) | 32000 (= none; same offset as active power) |
| 0x0885 | Mode | 2 = state of charge control |
| 0x0886 | SOC to stop | SOC / 0.4, so 250 = 100% (measured nearer 0.392%/bit on a SMILE-B3) |
| 0x0887-0x0888 | Time (32 bit) | seconds, after which the inverter takes back control |

Write all nine at once: a SMILE-B3 has been reported to ignore dispatch values written while dispatch is off.  Writing 0 to 0x0880 stops dispatch; when the time runs out the inverter stops by itself and resets the block to `0, 0, 32000, 0, 32000, 0, 0, 0, 0`.

**Reactive power: 32000, not 0.**  The dispatch guide's text and example write 0, but its own register table - and the V1.23 register list - give reactive power the same 32000 offset as active power, and the inverter parks it at 32000 when idle.  So 32000 means "none".  A SMILE-B3 ignores the value (tested: no difference between 0 and 32000, and its meter reports no reactive power), but a model that acts on it would read 0 as a large reactive power request.  If you write dispatch from your own Modbus TCP integration, use 32000.

Tested on a SMILE-B3: 3000W charge for 120s - grid import rose by 3000W, about 2730W reached the battery, and the inverter stopped on time and took back control.

# Front Panel
The screen turns off after 2 minutes without a key press (configurable).  **Any key wakes it** - that first press does nothing else, so you can't trigger anything by accident.

| Screen | Keys |
|---|---|
| Status pages | LEFT / RIGHT: Overview, Network, System.  SET or MID: menu.  RST: screen off |
| Menu | UP / DOWN: move.  SET, MID or RIGHT: select.  RST or LEFT: back |
| Editing values | UP / DOWN: change (hold to speed up, then in jumps of 10 and 100).  LEFT / RIGHT: next field.  SET or MID: accept.  RST: cancel |
| Confirm | SET or MID: go.  RST: back to editing |

- **Overview:** mode (Normal / Force charge / Force discharge / Hold), state of charge with a bar, battery, grid, solar and house load power.
- **Network:** WiFi signal and address, Modbus TCP state and clients, the inverter's Ethernet address.
- **System:** firmware, uptime, RS485 baud rate, inverter serial number, cache hit rate.
- **Menu:** Force charge / Force discharge (power, duration in hours:minutes, target SOC - pre-filled from your defaults, with a confirm screen before anything is sent), Stop (back to normal), Settings (default charge and discharge values, Max power, screen timeout, restart).  Settings are kept in flash and survive restarts and updates.

The header shows a flashing asterisk (running), **W** (WiFi), **E** (Ethernet link to the inverter) and **T** (a Modbus TCP client is connected).

# How To Build
## Parts
| Part | Notes |
|---|---|
| ESP32 board with an ESP-WROOM-32 | Either the 30-pin DevKit V1 (DOIT) or a 38-pin DevKitC-style board: same GPIOs, same firmware.  Other ESP32 boards work with changes to `include/pins.h` |
| RS485 module | Auto-direction type, or MAX3485 / MAX485 with DE/RE |
| W5500 Ethernet module | Optional.  Use its own RJ45 jack, which has the magnetics built in |
| Ethernet **crossover** cable or adapter | For the W5500 to the inverter's LAN port.  The W5500 can't swap the transmit and receive pairs itself (no auto-MDIX) and neither can the inverter, so a straight cable gives no link.  A short patch cable plus a crossover adapter works |
| 1.3" 128x64 SH1106 I2C OLED, 4-pin | Optional |
| 5-way navigation module with SET and RST buttons | Optional.  The 8-pin kind (COM, UP, DWN, LFT, RHT, MID, SET, RST) - plain switches, no resistors |
| Buck converter (e.g. CA-1235) set to 3.3V | |
| Inline fuse holder + 1A slow-blow (time-delay) fuse, 470µF 10V capacitor | |
| DB9 **male** solder connector + shell, 2-core cable | Power from the inverter |
| RJ45 breakout | For the RS485 cable |

## Power from the inverter
The inverter's female DB9 (where the AlphaESS WiFi dongle plugs in), looking straight at it:
- **Pin 5** (top left): ground
- **Pin 9** (bottom left): about +5.9V while the inverter is on.  Measured at ~345mA load with only 0.1-0.2V sag.
- Leave every other pin unconnected.

![Power path: DB9 pin 9 through a 1A slow-blow fuse to a 3.3V buck converter, then the ESP32's 3V3 pin](docs/power.svg)

- **Use the buck converter, not VIN / 5V** - that pin goes through the board's linear regulator, which would turn about 1W into heat.
- **Set the buck to 3.3V** (on USB or a bench supply) before connecting anything to it.
- **Wire the ESP32's power directly.**  Run the buck's 3.3V and GND straight to the ESP32's own 3V3 and GND pins with short, thick wires (soldered in the finished box), and feed the other modules from there.  Through breadboard rails and jumpers the ESP32 lost 0.5V and kept resetting as WiFi started.
- **Fit the fuse for the finished box.**  It protects the inverter's supply and the 5.9V wiring if something before the buck shorts (the buck protects everything after it).  A 1A slow-blow rides out the switch-on surge and WiFi's current bursts, which could blow a 500mA fast fuse.  For bench testing without one, measure DB9 pins 9 to 5 with a meter first: it should not read near 0Ω.
- **Connect the inverter's LAN (through the W5500 and a crossover) before relying on DB9 power.**  While the inverter has no network at all, its EMS treats whatever is on the DB9 as a hung Wi-Fi dongle and switches the port off for 5-8 seconds about every 75 seconds - AlphaRTU2TCP restarts each time (logged as `reset reason: power on`).  With the LAN connected and the cloud reachable it stops.
- **Don't connect USB while powered from the inverter.**  After the first flash, updates are over WiFi.

## Wiring
Both boards use the same GPIOs (from `include/pins.h`); only where they sit on the board differs.  Seen from above, USB at the bottom:

![ESP32 DevKit V1 30-pin pinout](docs/pinout-30pin.svg)

![ESP32 DevKitC-style 38-pin pinout](docs/pinout-38pin.svg)

![W5500 10-pin header](docs/w5500.svg)

Some 30-pin and 38-pin clones order their pins differently - check against the printing on your board.  The drawings are made by `docs/make_pinouts.py`; edit the pin lists there and run it again if you change `include/pins.h`.

GPIO0, 2, 5, 12 and 15 are read at power-on to decide how the ESP32 starts.  SET and Back use GPIO12 and 15, which is safe for plain switches to COM: an unpressed switch leaves the pin alone, and a pressed one pulls it low, which is harmless.  **Never connect anything with a pull-up resistor to GPIO12** (such as a navigation module with a VCC pin) - the board won't start.

| Device | Signal | ESP32 GPIO |
|---|---|---|
| RS485 module | RO / TXD | 16 (RX2) |
| | DI / RXD | 17 (TX2) |
| | DE + RE / EN (not used on auto-direction boards) | 33 |
| OLED | SDA / SCL | 21 / 22 |
| W5500 | SCK / MISO / MOSI | 18 / 19 / 23 |
| | CS / INT / RST | 5 / 4 / 13 |
| Navigation module | UP / DWN / LFT / RHT / MID | 32 / 25 / 26 / 27 / 14 |
| | SET | 12 |
| | RST (used as Back) | 15 |
| | COM | GND |

Every key uses the ESP32's internal pull-up, so no resistors are needed.  **Don't connect the navigation module's RST to the ESP32's EN pin.**  Mount the W5500 so its RJ45 jack is in the box wall and plug the inverter's LAN port straight in.

## Connecting to the inverter
The RS485 cable is a standard network cable.  On a SMILE-B3, pin 4 (blue) is B- and pin 5 (blue/white) is A+ - check with a meter (about 4.6V across the pair) as other models may differ.  Alpha2MQTT's README has the [full story](https://github.com/dxoverdy/Alpha2MQTT/tree/v1.27#connecting-to-your-alphaess).

# Ethernet Bridge
```
Home WiFi  <--  AlphaRTU2TCP (WiFi, NAT)  <--  W5500  <--  inverter LAN port
                192.168.50.1                                gets 192.168.50.2 by DHCP
```
Leave the inverter's network on DHCP (the default).  AlphaRTU2TCP gives it an address on its own private subnet and passes on your router's DNS server.  Change `BRIDGE_IP` in `include/config.h` if `192.168.50.x` is already used at home.  No W5500?  Set `ENABLE_ETHERNET_BRIDGE` to false - Modbus TCP works without it.

# Flashing
1. Install [VS Code](https://code.visualstudio.com/) and the **PlatformIO IDE** extension.  PlatformIO downloads the toolchain (Arduino core 3.3, via the pioarduino platform) and libraries on the first build; the first download is large.
2. Copy `include/secrets.h.example` to `include/secrets.h` and fill in your WiFi details and an OTA password.  `secrets.h` is git-ignored.
3. Review `include/config.h` (device name, baud rate, cache, pacing, bridge subnet, Modbus TCP mode).
4. **First flash over USB** (inverter power disconnected): select the `esp32` environment and Upload, or `pio run -e esp32 -t upload`, then `pio device monitor` (115200 baud).
5. **Afterwards, over WiFi:** `pio run -e esp32-ota -t upload` sends it to `AlphaRTU2TCP.local` using your OTA password.  If `.local` names don't work on your network, reserve an IP address for the device in your router, set it as `upload_port` under `[env:esp32-ota-ip]` in `platformio.ini`, and use `pio run -e esp32-ota-ip -t upload`.

**Reading the log without a USB cable:** everything the serial monitor shows is also available over WiFi on port 23.  From a Mac or Linux terminal run `nc AlphaRTU2TCP.local 23` (or the IP address); on Windows use PuTTY in Raw mode.  You get the recent history first - including the start-up messages - then new lines as they happen.  Press Ctrl+C to leave.  It's read-only; set `ENABLE_NETWORK_LOG` to false in `include/config.h` to turn it off.  To see every RS485 frame, uncomment `RTU_DEBUG_TX_RX` in `include/config.h` and upload over WiFi.

**Safe mode:** if new firmware crashes three times in a row soon after starting, AlphaRTU2TCP starts with only WiFi and OTA and the screen shows SAFE MODE.  Upload a fixed build as normal.

# Troubleshooting
- **Screen blank:** it sleeps after the timeout - press any key.  Otherwise check SDA/SCL; the serial log says `OLED not found` if it isn't answering.
- **Board won't start after wiring:** check nothing pulls GPIO12 high (only the SET switch to COM belongs there), and that nothing pulls GPIO2 high.
- **Inverter offline / NO-RSP:** check A+/B- (swap them if unsure) and the slave id.  Sporadic NO-RSP: try `RS485_MIN_COMMAND_INTERVAL_MS = 300`.
- **Ethernet "no Ethernet":** the W5500 didn't answer - check SCK/MISO/MOSI/CS and 3.3V, or lower `W5500_SPI_MHZ`.
- **OTA fails:** check the device's IP on the Network page and try it as `upload_port`; `Authentication Failed` means `OTA_PASSWORD` differs from the running firmware's.

# Licence and thanks
GPL-3.0, as Alpha2MQTT - see `LICENSE.txt`.  (c) Daniel Young.

Register details from AlphaESS's Modbus RTU register list (V1.23) and dispatch guide (V1.0).  Thanks to the AlphaESS DE team, and to the ha-alphaess-modbus and alphaess-modbus-controller projects for documenting dispatch behaviour on real systems.

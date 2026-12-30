# AlphaRTU2TCP
## Independent Modbus TCP, an optional cloud link and a full front panel for AlphaESS inverters - from one small box on the inverter

AlphaRTU2TCP replaces the AlphaESS Wi-Fi dongle with an ESP32 that plugs into the same DB9 port, and gives you control of your own system:

- **Your own Modbus TCP, over WiFi.** The inverter's RS485 (Modbus RTU) port becomes Modbus TCP on port 502, so Home Assistant, evcc, Node-RED or any Modbus client can read and control it - locally, with no cloud and no vendor app in the way.  If the inverter has its own Modbus TCP server, AlphaRTU2TCP can forward to that instead.
- **The AlphaESS cloud - if you want it.** Plug the inverter's LAN port into AlphaRTU2TCP's W5500 Ethernet module and it routes the inverter out over WiFi, so AlphaCloud and the app keep working (useful for battery warranty) without a cable back to the house.  One menu switch turns the cloud off again.
- **A front panel that manages the inverter**, like the display and buttons on AlphaESS's bigger models: force charge and discharge, every dispatch mode, time-of-use periods, PV and system setup, the inverter's network settings, the grid code, faults decoded into words, and a clock kept right from internet time.  Ideal for models like the SMILE-B3 that have no display at all.
- **Home Assistant ready**: a tested sensor package and dashboard in [`homeassistant/`](homeassistant/).
- **Powered by the inverter** from the dongle's DB9 port, with over-the-air updates, a network log and a safe mode.

The Ethernet module, display and buttons are all optional.  The minimum is an ESP32 and an RS485 module.

Developed and tested on a **Storion SMILE-B3** (no Modbus TCP of its own), and read end to end on a bare **SMILE 5** (see [Connecting to the inverter](#connecting-to-the-inverter)).  Other AlphaESS models with RS485 Modbus (SMILE-T10, SMILE-G3, Storion T30, SMILE-B3-PLUS...) should work.  Everything that was tested on real hardware, and how, is in [docs/smile-b3-survey.md](docs/smile-b3-survey.md).

> **Looking for MQTT?** [Alpha2MQTT](https://github.com/dxoverdy/Alpha2MQTT) is the sister project: it reads the inverter itself and publishes friendly, named, scaled values over MQTT.  AlphaRTU2TCP passes Modbus straight through and leaves the register map to tools built for it.

---

## Contents
[Choosing your setup](#choosing-your-setup) · [Parts](#parts) · [Power](#power) · [Wiring](#wiring) · [Connecting to the inverter](#connecting-to-the-inverter) · [Flashing](#flashing) · [Front panel](#front-panel) · [Web panel](#web-panel) · [Modbus TCP](#modbus-tcp) · [Home Assistant](#home-assistant) · [Dispatch: force charge, discharge and other modes](#dispatch-force-charge-discharge-and-other-modes) · [Inverter clock](#inverter-clock) · [Ethernet bridge and the cloud](#ethernet-bridge-and-the-cloud) · [Logs, updates and safe mode](#logs-updates-and-safe-mode) · [Restarting the inverter by hand](#restarting-the-inverter-by-hand) · [Troubleshooting](#troubleshooting) · [Help wanted](#help-wanted-an-inverter-with-its-own-modbus-tcp)

---

# Choosing your setup

| You want | Build | Power |
|---|---|---|
| **Local Modbus TCP and the AlphaESS cloud** | ESP32 + RS485 + W5500 (+ crossover) | From the DB9 - simplest. |
| **Local Modbus TCP, no cloud at all** | ESP32 + RS485 - no W5500, or *Connections → Ethernet bridge* off | From the DB9.  Get the inverter online through the bridge once first if you can, and avoid "LAN but no internet" - see [Power](#power).  This is how Alpha2MQTT users run: dongle out, RS485 only. |
| **Your inverter already has Modbus TCP** | ESP32 + RS485 + W5500 | AlphaRTU2TCP finds it and relays to it (*Connections → Modbus TCP → Auto*) - with or without the cloud - and still gives you the panel. |

Add the OLED and navigation buttons to any of them for the front panel.

# Parts
| Part | Notes |
|---|---|
| **ESP32 board with an ESP-WROOM-32** | The 30-pin DevKit V1 (DOIT) or a 38-pin DevKitC-style board: same GPIOs, same firmware.  Other ESP32 boards work with changes to `include/pins.h` |
| **RS485 module** | The 4-pin auto-direction kind (VCC, TXD, RXD, GND), or a MAX485 / MAX3485 board with DE/RE |
| **RJ45 breakout** + a network cable | For the RS485 connection to the inverter |
| W5500 Ethernet module (10-pin) | Optional: the cloud link / inverter LAN.  Use its own RJ45 jack, which has the magnetics built in |
| Ethernet **crossover** adapter or cable | Needed with the W5500.  Neither the W5500 nor the inverter can swap the send and receive pairs (no auto-MDIX), so a straight cable gives no link.  A short patch cable plus a crossover adapter works |
| 1.3" 128x64 SH1106 I2C OLED, 4-pin | Optional: front panel |
| 5-way navigation module with SET and RST buttons | Optional: front panel.  The 8-pin kind (COM, UP, DWN, LFT, RHT, MID, SET, RST) - plain switches, no resistors, no VCC pin |
| **Buck converter set to 3.3V**, at least 1A out (e.g. an MP1584 module) | For DB9 power: about 5.9V in |
| **1000µF 10V electrolytic + 100nF ceramic** | Across 3.3V and GND at the ESP32 (470µF also works) |
| **Inline fuse holder + 1A slow-blow fuse** | In the DB9 +5.9V wire |
| **DB9 male** solder connector + shell, 2-core cable | Power from the inverter |

# Power
There are three ways to power AlphaRTU2TCP.  **Use one at a time - never the DB9 and USB together.**

| Source | Into | Needs | Notes |
|---|---|---|---|
| **The inverter's DB9** (pin 9 +5.9V, pin 5 GND) | Buck converter → ESP32 **3V3** pin | Buck at 3.3V, ≥1A; 1A slow-blow fuse | No extra supply.  The box draws about 0.3-0.45W (ESP32 + WiFi + W5500).  Bypasses the ESP32 board's own regulator, so nothing runs hot |
| **USB** | The ESP32's USB socket | A 5V phone charger, ≥1A | The board's regulator makes 3.3V for everything (about 0.5W of heat with the W5500 - warm, not hot) |
| **A 5V supply** | ESP32 **5V / VIN** pin | 5V ±5%, ≥1A | As USB.  Don't feed the 3V3 pin from the buck at the same time |

![Power options: DB9 through fuse and buck, or USB / 5V](docs/power.svg)

**DB9 power - the details**
- The inverter's female DB9, looking straight at it: **pin 5** (top left) ground, **pin 9** (bottom left) about **+5.9V** while the inverter is on (measured: ~345mA with only 0.1-0.2V sag).  Leave every other pin alone - they carry the inverter's RS-232 link to its dongle (±5.7V; never connect them to the ESP32).
- **Use the buck converter, not the 5V / VIN pin** - through the board's linear regulator 5.9V would turn about 1W into heat.
- **Set the buck to 3.3V** on USB or a bench supply before connecting anything to it.
- **Wire the ESP32's power directly**: the buck's 3.3V and GND straight to the ESP32's own 3V3 and GND pins with short, thick wires (soldered in the finished box), and feed the modules from there.  Through breadboard rails and jumpers the ESP32 lost 0.5V and kept resetting as WiFi started.
- **Fit the fuse.**  It protects the inverter's supply and the 5.9V wiring if something before the buck shorts (the buck protects everything after it).  A 1A slow-blow rides out the switch-on surge and WiFi's current bursts, which can blow a 500mA fast fuse.  Bench testing without one?  Measure DB9 pins 9 to 5 with a meter first: not near 0Ω.

**The inverter and its network**
- **After swapping out the dongle, get the inverter online through the bridge** (crossover adapter, cloud on), even if you later want no cloud.  On the very first evening, with the dongle just out, no network and a lot of restarts, the SMILE-B3 once switched the DB9 off for a few seconds about every 75 seconds until it got online.  It was a fault condition from that first day's setup: retests over the next days - no network for hours, the dongle put back and swapped out again - never brought it back, and it hasn't happened since.  The possible causes, and a hold-up capacitor design in case you ever need one, are in [docs/issues-encountered.md](docs/issues-encountered.md).
- **Don't try to fool it with "LAN but no internet"** (*Inverter cloud* off): about 7 minutes after losing the internet the SMILE-B3 **stopped answering RS485** altogether until the cloud came back.  So a no-cloud build should have **no inverter network at all** (no W5500, or the bridge off).

# Wiring
Both boards use the same GPIOs (`include/pins.h`); only where the pins sit differs.  Each drawing shows every module and every wire, seen from above with USB at the bottom.  Some clones order their pins differently - check against the printing on your board.

**30-pin ESP32 DevKit V1**

![Complete wiring, 30-pin DevKit V1](docs/wiring-30pin.svg)

**38-pin DevKitC-style board**

![Complete wiring, 38-pin DevKitC-style board](docs/wiring-38pin.svg)

| Module | Module pin | ESP32 GPIO |
|---|---|---|
| RS485 (4-pin) | TXD / RXD | 16 (RX2) / 17 (TX2) |
| | DE + RE (MAX485 boards only) | 33 |
| | VCC / GND | 3V3 / GND |
| OLED | SDA / SCL | 21 / 22 |
| | VCC / GND | 3V3 / GND |
| W5500 | SCLK / MISO / MOSI | 18 / 19 / 23 |
| | SCS / INT / RST | 5 / 4 / 13 |
| | 3.3V / GND | 3V3 / GND (5V and NC: not connected) |
| Navigation | UP / DWN / LFT / RHT / MID | 32 / 25 / 26 / 27 / 14 |
| | SET / RST (used as Back) | 12 / 15 |
| | COM | GND |
| Capacitors | 1000µF (+) and 100nF | across 3V3 and GND, close to the ESP32; stripe (−) to GND |

**Pin-by-pin references:** [30-pin pinout](docs/pinout-30pin.svg) · [38-pin pinout](docs/pinout-38pin.svg) · [W5500 header](docs/w5500.svg).  The drawings are generated by `docs/make_pinouts.py` - edit its pin lists and run it again if you change `include/pins.h`.

**Notes**
- GPIO0, 2, 5, 12 and 15 are read at power-on to decide how the ESP32 starts.  SET and Back use GPIO12 and 15, which is safe for **plain switches to COM**: unpressed they leave the pin alone, pressed they pull it low, which is harmless.  **Never connect anything with a pull-up resistor to GPIO12** (such as a navigation module with a VCC pin) - the board won't start.
- Every key uses the ESP32's internal pull-up: no resistors.  **Don't connect the navigation module's RST to the ESP32's EN pin.**
- Feed the W5500 from its **3.3V** pin; leave its 5V pin empty.
- Mount the W5500 so its RJ45 jack is in the box wall.

# Connecting to the inverter
- **RS485:** a standard network cable from the RJ45 breakout to the inverter's RS485 port.  On a SMILE-B3, **pin 5 (blue/white) is A+** and **pin 4 (blue) is B−** - check with a meter (about 4.6V across the pair) as other models may differ.  Address 85 (0x55), 9600 baud - found automatically.
- **LAN (optional):** the W5500's jack → crossover adapter → patch cable → the inverter's LAN port.  Leave the inverter's network on DHCP (the default); within a minute it gets 192.168.50.2 from AlphaRTU2TCP and, with the cloud on, reappears in AlphaCloud by itself.
- **Power:** the DB9 into the dongle port (or USB / 5V - see [Power](#power)).

**On a SMILE 5** (tested on one bare unit, without batteries):
- Its Modbus port is **LAN2** (RJ45): pin 5 = A+ and pin 4 = B− per AlphaESS's V1.23 document - check with a meter.
- **Modbus must be enabled on the inverter's display** first.
- 9600 baud by default (its 0x0810 also offers 115200 and 256000; AlphaRTU2TCP finds any of the three).
- Tested on USB power only; powering from a SMILE 5's DB9 is unproven.
- Registers it lacks read 0 up to 0x110F, so a 0 doesn't prove a register exists; above that it is silent, and AlphaRTU2TCP answers clients with exception 0B after about 1.4 seconds.
- Choose *AlphaRTU2TCP → Model → SMILE 5*: its multipliers, and a 300ms gap between RS485 commands as AlphaESS's document asks (see [Inverter model](#front-panel)).

# Flashing
1. Install [VS Code](https://code.visualstudio.com/) and the **PlatformIO IDE** extension.  PlatformIO downloads the toolchain (Arduino core 3.3, via the pioarduino platform) and libraries on the first build; the first download is large.
2. Copy `include/secrets.h.example` to `include/secrets.h` and fill in your WiFi details and an OTA password.  `secrets.h` is git-ignored.
3. Review `include/config.h` (device name, defaults for the connection settings, cache, clock time zone).
4. **First flash over USB** (inverter power disconnected): the `esp32` environment → Upload, or `pio run -e esp32 -t upload`, then `pio device monitor` (115200 baud).
5. **Afterwards, over WiFi:** `pio run -e esp32-ota -t upload` sends it to `AlphaRTU2TCP.local` using your OTA password.  If `.local` names don't work on your network, reserve an IP address for the device in your router, set it as `upload_port` under `[env:esp32-ota-ip]` in `platformio.ini`, and use `pio run -e esp32-ota-ip -t upload`.
6. **Or through the web panel:** *Firmware update* on the page, or from a command line `curl -u admin:PASSWORD -F firmware=@.pio/build/esp32/firmware.bin http://AlphaRTU2TCP.local/api/update` - plain HTTP, so it also works through an SSH tunnel or a VPN when you're not at home.  Keep the box itself off the internet: its web panel and OTA aren't built to face it, and Modbus TCP has no password at all.

# Front panel
![A tour of the front panel: status pages, force charge with its confirm screen, time of use, faults, clock sync, connections, the grid code and WiFi set-up](docs/panel/tour.gif)

*The real panel code, run on a computer by [`tools/panel-sim`](tools/panel-sim/) - exactly what the OLED shows.*

| | | |
|---|---|---|
| ![Overview](docs/panel/overview.png) | ![Menu](docs/panel/menu.png) | ![Force charge](docs/panel/force-charge.png) |
| Overview | Menu | Force charge |
| ![Confirm](docs/panel/confirm.png) | ![Time of use](docs/panel/time-of-use.png) | ![Faults and status](docs/panel/faults.png) |
| Confirm before sending | Time of use | Faults & status |
| ![Clock](docs/panel/clock.png) | ![Cloud-off warning](docs/panel/connections-warning.png) | ![Grid code warning](docs/panel/grid-code-warning.png) |
| Clock sync | Cloud-off warning | Grid code warning |

**WiFi from the panel** - a new network or device name without reflashing (details under *Menu → WiFi* below):

| | | |
|---|---|---|
| ![WiFi menu](docs/panel/wifi-menu.png) | ![WiFi status](docs/panel/wifi-status.png) | ![Device name editor](docs/panel/wifi-name.png) |
| WiFi menu | Status | Device name |
| ![Networks in range](docs/panel/wifi-networks.png) | ![Password editor](docs/panel/wifi-password.png) | ![Connect confirmation](docs/panel/wifi-connect.png) |
| Networks in range | Password | Confirm, with the fallback |
| ![Joined](docs/panel/wifi-joined.png) | | |
| Joined - only now saved | | |

The panel is for **managing** the inverter, not just reading numbers.  The screen turns off after 2 minutes without a key press (configurable, to spare the OLED).  **Any key wakes it** - that first press does nothing else, so you can't trigger anything by accident.

| Screen | Keys |
|---|---|
| Status pages | LEFT / RIGHT: Overview, Network, System.  SET or MID: menu.  RST: screen off |
| Menus | UP / DOWN: move.  SET, MID or RIGHT: open.  RST or LEFT: back one level |
| Editing | UP / DOWN: next / previous field.  LEFT / RIGHT: change (hold to speed up, then in jumps of 10 and 100).  SET or MID: accept.  RST: cancel |
| Confirm | SET or MID: go.  RST or LEFT: back |
| Long pages | UP / DOWN: scroll.  SET: refresh or act (see the bottom line).  RST: back |

**Header flags** (top right), e.g. `*RWEG1`: `*` flashes while the firmware runs; **R** the inverter is answering on RS485; **W** WiFi connected; **E** Ethernet link to the inverter's LAN port; **G** gateway - AlphaRTU2TCP answers Modbus TCP itself over RS485 (always, on a B3) - or **N** when forwarding to an inverter's own Modbus TCP server; and the number of Modbus TCP clients connected (`1` = e.g. Home Assistant).

**Status pages**
- **Overview:** mode, state of charge with a bar, battery, grid, solar and house load power.
- **Network:** WiFi signal and address, Modbus TCP state and clients, the inverter's Ethernet address.
- **System:** firmware, uptime, RS485 baud rate, inverter serial number, cache hit rate.

**Menu**
- **Dispatch**
  - *Force charge* / *Force discharge*: power (up to 32kW - the inverter holds itself to its own limit, ~3kW on a B3), time (hh:mm), target SOC - pre-filled with what you last sent, confirmed before sending.  Ends by itself once the target is reached.
  - *Other modes*, each on a timer (power and time pre-filled with what you last used): PV-only charging (with a charge limit), Load following and Normal + limit (with a limit both ways), Maximise output, Optimise consumption, Charge from grid, No battery charge.
  - *Active dispatch*: what the inverter has been told to do (by the panel, Home Assistant or anything else) - SET stops it.
  - *Stop*: back to normal.
- **Time of use**: read from the inverter when you open it - charge periods on/off, charge periods 1 and 2 (HH:MM-HH:MM), stop-charging SOC, discharge periods on/off, discharge periods 1 and 2, backup reserve.  Change what you like, then *Save changes*: one write, read back to confirm it stuck.  Leaving with unsaved changes asks first.
- **Faults & status**: system, inverter and battery faults and warnings in words (raw values underneath), battery and relay status, working mode, lowest/highest cell voltage and temperature.  SET re-reads.
- **Clock**: the inverter's clock beside internet time, live, and how far apart they are; SET sets the inverter's clock.  *Auto sync*: off, or every 1, 6, 12 or 24 hours.  *Time zone*: the place whose local time the inverter keeps (see [Inverter clock](#inverter-clock)).
- **System setup**: AC-coupled PV size, DC PV size (hybrids), max feed-in %.  *Advanced* (behind a warning): system mode AC/DC/hybrid, meter/CT type, grid and PV CT ratios, battery-ready.  Each is written on its own (never as a block - the block also holds the Modbus address) and read back.
- **Inverter LAN**: the inverter's own network settings as it reports them (DHCP or static, IP, mask, gateway).  *Use DHCP* in one step - handy when an installer left a static address - or set a static address (it must be in 192.168.50.x for the bridge).  On a SMILE-B3 the change is accepted but doesn't take effect while it's running - expect it at the inverter's next restart.
- **WiFi** - change networks without reflashing (a new router, say):
  - *Status*: the network in use (*saved* or *built-in*), IP address, signal and device name.
  - *Name*: the device name - its hostname and `<name>.local` address, so several boxes can share a network.  Letters, digits and `-`.
  - *Network*: scans and lists the networks in range (strongest first), or *Type a name...* for a hidden one.  Choosing a secured network asks for its password straight away.
  - *Password*: shows only *unchanged* / *new* / *none*.
  - *Connect* tries the new details.  If they don't connect within 25 seconds it goes back to the network it was on; nothing is saved until a network has actually been joined.
  - *Clear* forgets the saved network and name: back to `DEVICE_NAME` on the network built in from `secrets.h`.
  - Text is entered with the keys: UP/DOWN change the character under the cursor (hold to go faster), LEFT/RIGHT move, MID deletes, SET keeps, BACK cancels.
  - **The built-in network is a permanent fallback**: if a saved network is unreachable for 2 minutes, the box also tries the one it was built with, taking turns, so a mistake can't strand it.
  - **Everything else works without WiFi** - the panel, the display, RS485 and dispatch carry on while it's offline or retrying, and the network list still works, so new details can always be entered at the box.
- **Connections**:
  - *Ethernet bridge* on/off - whether the W5500 runs at all.  Off: the inverter's LAN port sees no link, exactly as if nothing were plugged in.
  - *Inverter cloud* on/off (live) - with the bridge on, whether the inverter's traffic is routed on to the internet.  Off: it keeps its link, address and DNS but can't get out.  **Turning it off shows a warning** - a SMILE-B3 stops answering RS485 about 7 minutes after losing the internet (see [Power](#power)).
  - *Modbus TCP*: Auto (relay to the inverter's own server if it has one, otherwise RS485) / RS485 only / Inverter's own / Off.
  - *TCP writes*: allowed / read-only (live).
  - Ethernet and Modbus TCP changes take effect after a restart, which the panel offers.
- **Grid code**: the current safety standard (e.g. G99) and the full list from AlphaESS's V1.39 document.  Changing it takes two warning screens - **the grid code is part of your DNO connection approval; change it only when approved** - then it's written, the 27 trip settings are compared before and after, and the result says how many the inverter changed.  *Trip settings* lists them (view only).
- **AlphaRTU2TCP**: *Model* (inverter model) and *Multipliers* (below), force charge/discharge starting values, screen timeout, *Power-cycle help* (the manual restart sequence), restart AlphaRTU2TCP.

Not offered, on purpose: the Modbus address and baud rate (changing them cuts AlphaRTU2TCP off), the battery's main switch, factory reset and AlphaESS's factory/test registers, and restarting the inverter over Modbus (AlphaESS document a register for it, but the same register does a factory reset with a different value, and no B3 is known to support it).

**Inverter model and multipliers.**  AlphaESS models don't all scale a register the same way: a SMILE-B3 reports its inverter temperature in 0.01°C, a SMILE 5 in 0.1°C.  *AlphaRTU2TCP → Model* picks the multipliers for the few registers the panel and dispatch turn into units:

| Register | What | SMILE-B3 | SMILE 5 |
|---|---|---|---|
| 0x0102 | Battery SOC | ×0.1 % | ×0.1 % (assumed) |
| 0x0107 / 0x010A | Cell min / max voltage | ×0.01 V | ×0.01 V (assumed) |
| 0x010D / 0x0110 | Cell min / max temperature | ×0.1 °C | ×0.1 °C (assumed) |
| 0x0435 | Inverter temperature | ×0.01 °C | ×0.1 °C |
| 0x0850 / 0x0855 | Backup reserve / charge stop SOC | ×1 % | ×1 % |
| 0x0886 | Dispatch SOC | ×0.4 % | ×0.4 % |
| - | Command gap: least time between RS485 commands | none | 300ms (AlphaESS's V1.23 asks for >300ms; not measured) |

"Assumed" means not yet checked: the SMILE 5 tested had no batteries.  For any other model choose *Other*: it starts from the model you had, and *Multipliers* lets you change just the register that reads wrong.  Changing a multiplier on a preset switches to *Other* for you.  If yours needs something different, please open an issue with the register, the raw value and what it should read, so the presets can grow.  Modbus TCP clients always get raw registers - this only affects the panel and dispatch.

# Web panel
The same front panel in a browser: open **http://AlphaRTU2TCP.local/** (or its IP address) on your home network.  You see the real screen, updated a couple of times a second, and the buttons work exactly like the keys on the box - every menu, setting and dispatch is there.  Keyboard: arrow keys, Enter = MID, space = SET, Escape = BACK.  (The screen view needs the OLED fitted; the API below works without one.)

<img src="docs/panel/web-panel.png" width="350" alt="The web panel in a browser">

**Login:** user `admin`, password = your `OTA_PASSWORD` from `include/secrets.h`.  To use a different one, add `#define WEB_PASSWORD "..."` to secrets.h.  **It's plain HTTP**, so the password isn't encrypted on the network: fine on a home network you trust, but **never forward port 80 to the internet**.  To turn the web panel off, set `ENABLE_WEB_PANEL = false` in `include/config.h`.

**API** - for scripts, Home Assistant `rest` commands or an AI assistant.  Every request needs the login (`curl -u admin:PASSWORD ...`):

| Request | What it does |
|---|---|
| `GET /api/status` | JSON: firmware, uptime, starts by cause, free memory, WiFi signal, inverter online, RS485/relay state, Ethernet link, inverter IP, Modbus TCP mode and clients, bus statistics, inverter clock |
| `GET /api/settings` | JSON: AlphaRTU2TCP's own settings |
| `POST /api/settings` | Change any of: `ethernet`, `cloud`, `modbusTcpWrites` (1/0); `modbusTcpMode` (`auto`, `rs485`, `inverter`, `off`); `timeZone` (e.g. `Europe/London`); `clockSyncHours`, `screenTimeoutSeconds`; dispatch starting values `chargeWatts`, `chargeMinutes`, `chargeSoc`, `dischargeWatts`, `dischargeMinutes`, `dischargeSoc`, `modeWatts`, `modeMinutes`.  Saved straight away (out-of-range values are clamped, as on the panel); the reply says `restartNeeded: true` when a change (Ethernet, Modbus TCP mode) only takes effect after a restart |
| `GET /api/timezones` | The time zone names `timeZone` accepts |
| `POST /api/settings` (model) | `inverterModel` (`smile-b3`, `smile5`, `other`); one multiplier: `scale.<name>=0.1` with `<name>` one of `batterySoc`, `cellVolts`, `cellTemp`, `inverterTemp`, `reserveStopSoc`, `dispatchSoc` and a value of 0.001, 0.01, 0.1, 0.4, 1 or 10 (switches to `other`).  `GET` shows the model and the `multipliers` in use |
| `POST /api/restart` | Restart AlphaRTU2TCP |
| `GET /api/wifi` | The device name, the network in use (`builtIn` or `saved`), connection, IP, signal, and the last *Connect* result (`join`: `trying`, `joined`, `failed`) |
| `GET /api/wifi/scan` | The networks in range: `ssid`, `rssi`, `open` |
| `POST /api/wifi/connect` | `ssid`, `password` (leave it out to keep the current one on the same network), `deviceName` (optional).  Tried as on the panel: saved only if it connects, otherwise back to the network in use within 25 seconds |
| `POST /api/wifi/clear` | Forget the saved network and name (back to the built-in network and `DEVICE_NAME`) |
| `POST /api/update` | Install firmware: a multipart upload, field `firmware`, of `.pio/build/esp32/firmware.bin`.  The box restarts when it's done |
| `POST /api/key?k=...` | Press a key: `up`, `down`, `left`, `right`, `mid`, `set`, `back` |
| `GET /api/screen` | The screen as 1024 bytes (128x64, one bit per pixel, 8-pixel-high strips like the SSD1306's memory) |

```sh
curl -u admin:PASSWORD http://AlphaRTU2TCP.local/api/status
curl -u admin:PASSWORD -X POST -d "modbusTcpWrites=0" http://AlphaRTU2TCP.local/api/settings   # read-only Modbus TCP
curl -u admin:PASSWORD -X POST -d "ethernet=1" http://AlphaRTU2TCP.local/api/settings && \
curl -u admin:PASSWORD -X POST http://AlphaRTU2TCP.local/api/restart                           # bridge on
```
Inverter settings (dispatch, time periods, grid code...) aren't separate API calls on purpose: they go through the panel's menus - with the same checks and warnings - using `/api/key`, or through Modbus TCP.

# Modbus TCP
Point your Modbus client at **AlphaRTU2TCP's IP address, port 502, unit id 85**.

**Writing your own integration?** [docs/smile-b3-survey.md](docs/smile-b3-survey.md) has every register as a real SMILE-B3 returns it, the places AlphaESS's documents get the scaling wrong, how to calculate house load correctly, and every dispatch mode tested.

**How it works**
1. AlphaRTU2TCP runs its own Modbus TCP server and answers each request over RS485 - with or without the Ethernet bridge.
2. In *Auto* mode, whenever the inverter gets an address on the bridge, AlphaRTU2TCP checks with a real register read whether it answers Modbus TCP itself.  If it does, AlphaRTU2TCP **relays** to it: your clients still connect to AlphaRTU2TCP, which asks the inverter's own server over the LAN instead of RS485 - with the same cache, so the inverter's server isn't hammered - and the panel reads that way too.  The relay connects from AlphaRTU2TCP's own bridge address, so it works **with the cloud off**.  If the inverter's server stops answering, it goes back to RS485.  (A SMILE-B3 has no Modbus TCP of its own.)

**Supported functions:** 03 read holding registers (up to 125 at a time), 06 write single register, 16 write multiple registers.  Others get exception 01.  If the inverter doesn't answer, the client gets exception 0B; while AlphaRTU2TCP is still looking for the inverter, 0A.  **A SMILE-B3 doesn't answer function 06 itself**, so AlphaRTU2TCP sends every single-register write on as a one-register function 16 and replies to your client as function 06 - single writes from Home Assistant and the like just work.  Up to 4 clients at once.

**Speed.** RS485 runs at 9600 baud, but a whole block of registers comes back in one reply: 125 registers take about 0.3 seconds, one register about 50ms.  **Read in blocks.**  Values are **cached for 10 seconds** (AlphaESS's own systems refresh at most every 10s) and shared by every client and the panel, so repeated reads cost nothing - in a load test 4 clients made 10,486 requests in a minute, every reply correct.  Writes always go straight to the inverter and clear the written registers from the cache.  A request the inverter doesn't answer is retried once before the client is told; if it stops answering altogether, AlphaRTU2TCP pauses for 5 seconds at a time and answers clients straight away, so the panel stays responsive.  (Inverters answer registers within their own range even if AlphaESS doesn't list them - a SMILE-B3 returned a value for 0x0200, a SMILE 5 reads 0 for everything up to 0x110F - but are silent far outside it, e.g. 0xFFFD; each silent read costs about 1.5 seconds, so don't poll those.)  AlphaESS's documents ask for 300ms between commands; a B3 doesn't need it (`RS485_MIN_COMMAND_INTERVAL_MS`).

**Security:** anything on your network can use port 502, and writes change inverter settings.  Set *Connections → TCP writes* to read-only if you only read.  Some registers are **never written, whoever asks** (exception 02): 0x012E battery MOS, 0x080F/0x0810 the inverter's own Modbus address and baud rate (would cut AlphaRTU2TCP's link), and 0x1100-0x1118 (restart, factory reset, factory test).  The EMS outputs 0x08B0/0x08B1 (bypass control, system fault output) are left to you.

# Home Assistant
[`homeassistant/alphartu2tcp.yaml`](homeassistant/alphartu2tcp.yaml) is a tested package for HA's built-in Modbus integration:
- about 40 sensors - power, charge, voltages, frequencies, temperatures, dispatch state, faults - decoded as in the survey (correct scaling, house load from the inverter's AC power, grid current from power and voltage);
- the inverter's own lifetime kWh totals (grid in and out, battery charge and discharge, solar) for the **Energy dashboard**, plus daily totals;
- entity names matching the Alpha2MQTT dashboards (`sensor.alpha_*`);
- **dispatch control, the same as the panel's Dispatch menu**: scripts for force charge, force discharge, the other modes (1, 3, 4, 5, 6, 7, 19, with a limit where the mode takes one) and stop, their settings as helpers (`input_number.alpha_charge_power` etc.), and `sensor.alpha_dispatch_status` in words ("Force charge 3000 W to 100%").  Each start writes the nine dispatch registers in one request, exactly as the panel does; use the scripts in your own automations too.

Copy it into your config's `packages` folder (with `homeassistant: packages: !include_dir_named packages` in `configuration.yaml`), change `host` to your AlphaRTU2TCP's address and restart.

[`homeassistant/alpha-dashboard.yaml`](homeassistant/alpha-dashboard.yaml) is a matching dashboard built only from Home Assistant's own cards - no HACS: power flow, a battery gauge, live tiles, today's totals, charts of the last 6 hours, 24 hours and 7 days with **battery % drawn beneath the power on the same time range**, the energy cards, and pop-up boxes when a dispatch is running or a fault appears.  Its **Dispatch** tab has the panel's whole Dispatch menu: the active dispatch with a stop button, force charge and discharge (power, time, SOC), and the other modes with a description of each - every start asks for confirmation.  Create a new dashboard, open its raw configuration editor and paste it in.

**Energy dashboard** (Settings → Dashboards → Energy): grid = `sensor.alpha_system_total_energy_imported_from_grid` / `..._exported_to_grid`, power `sensor.alpha_grid_power`; solar = `sensor.alpha_system_total_solar_energy`, power `sensor.alpha_solar_power`; battery = `sensor.alpha_battery_total_discharge_energy` / `..._charge_energy`, power `sensor.alpha_battery_power`, SOC `sensor.alpha_battery_soc`; home = `sensor.alpha_reimann_load`, power `sensor.alpha_load`.

HA's Modbus integration can't attach YAML sensors to a device, so they appear under Settings → Entities (search "Alpha").  For dispatch automations and more dashboards, [ha-alphaess-modbus](https://github.com/ramonvanraaij/ha-alphaess-modbus) works over AlphaRTU2TCP too.

# Dispatch: force charge, discharge and other modes
The panel (or your own Modbus client) uses the inverter's **dispatch** function, from AlphaESS's *Modbus/Server API Guide*: nine registers written together in one request.

| Register | Meaning | Value |
|---|---|---|
| 0x0880 | Status | 1 = dispatch on, 0 = off |
| 0x0881-0x0882 | Active power (32 bit) | 32000 + watts to discharge, 32000 − watts to charge |
| 0x0883-0x0884 | Reactive power (32 bit) | 32000 (= none; same offset as active power) |
| 0x0885 | Mode | 2 = charge/discharge to a target SOC; others below |
| 0x0886 | SOC to stop | SOC / 0.4, so 250 = 100%.  One SMILE-B3 test stopped nearer 0.38%/bit (its SOC register lags); a 100% target hasn't been tested |
| 0x0887-0x0888 | Time (32 bit) | seconds, after which the inverter takes back control |

- **Write all nine at once.**  Writing 0 to 0x0880 stops dispatch; when the time runs out the inverter stops by itself and resets the block to `0, 0, 32000, 0, 32000, 0, 0, 0, 0`.
- **Reaching the target doesn't end a dispatch** - the inverter stops the battery but holds it idle until the timer runs out.  AlphaRTU2TCP ends a charge or discharge dispatch itself once the battery has sat idle for 60 seconds (from the panel or any client; `DISPATCH_AUTO_STOP`).
- **A dispatch survives AlphaRTU2TCP restarting** - the inverter keeps its own timer.
- **Power above the rating is safe**: a B3 asked for 4, 5 or 6kW held at its 60A limit (~2,980W battery side).
- **Nothing discharges below the backup reserve** (Time of use → Backup reserve).
- **Reactive power: write 32000, not 0** - see the survey for why.

| Mode | What it does (tested on a SMILE-B3 at night and with ~1-2kW of solar) |
|---|---|
| 1 PV-only charging | Charges from spare solar only (never the grid) and never powers the house.  **The power is the charge limit: write it as a charge (e.g. 32000 − 1500); 0 means no charging at all** |
| 2 SOC control | Force charge or discharge at the set power to the target SOC |
| 3 Load following | Self-consumption with a limit (+W) both ways: discharges up to it for the house, charges from spare solar up to it, exports the rest |
| 4 Maximise output | Discharges at full power, exporting it and all the solar |
| 5 Normal + limit | As mode 3: battery held to the limit (+W) both ways, charging and discharging |
| 6 Optimise consumption | Charges at full rate (~2.7kW): solar first, the grid makes up the rest |
| 7 Charge from grid | Charges from the grid at full rate |
| 19 No battery charge | Powers the house from the battery but never charges: all spare solar is exported (the power value made no difference) |

In normal running (no dispatch) the battery keeps the grid within about ±75W of zero, charging from spare solar and covering the house.

# Inverter clock
The inverter's clock drifts (a SMILE-B3 was 4 minutes slow after a few days), and its time-of-use periods run on it - a slow clock can mean minutes of charging at the day rate.  AlphaRTU2TCP gets the time from internet time servers and sets the inverter's clock every 24 hours (*Clock → Auto sync*: off, 1, 6, 12 or 24h) if it has drifted by 2 seconds or more.  **Auto sync starts off** on a new box, so the clock is never set until you've chosen the time zone: choose it, then turn *Auto sync* on.  **Time zone** (*Clock → Time zone*, a list of 75 places, or the web API): the inverter keeps local time for it, as AlphaESS's cloud does - pick the same zone as the cloud, or the two will keep correcting each other.  When the clocks change for summer time, AlphaRTU2TCP checks the inverter's clock within a minute instead of waiting for the next sync.  It starts on UTC until you choose (`CLOCK_TIMEZONE` in `include/config.h`).

**The charge and discharge periods are not moved.**  They run on the inverter's clock, so a tariff that keeps GMT all year (Economy 7) needs its times moving by an hour when the clocks change: in the UK, an hour earlier in summer (e.g. 00:30-07:30 GMT becomes 01:30-08:30 BST).  Tested: with the clock synced, Economy 7's 07:30 end switched the house from grid to battery within 10 seconds of 07:30:00.

# Ethernet bridge and the cloud
```
Home WiFi  <--  AlphaRTU2TCP (WiFi, NAT)  <--  W5500  <--  crossover  <--  inverter LAN port
                192.168.50.1                                                gets 192.168.50.2 by DHCP
```
AlphaRTU2TCP acts as a small router for the inverter's LAN port.  None of the connection settings change anything in the inverter - they are all about what AlphaRTU2TCP does:

| Setting | Where it acts | On | Off |
|---|---|---|---|
| **Ethernet bridge** | The W5500 (needs a restart) | The inverter's LAN port has a link; AlphaRTU2TCP hands it 192.168.50.2, a gateway and your router's DNS (DHCP) | The W5500 isn't started: the inverter's LAN port sees no link at all, as if unplugged |
| **Inverter cloud** | AlphaRTU2TCP's routing (NAT), live; only with the bridge on | The inverter's traffic is passed on to the internet over WiFi - AlphaCloud works | Nothing is routed beyond 192.168.50.x - not just DNS, all of it.  Link, address and DNS stay, so the inverter believes it's online but can't reach anything |
| **Modbus TCP** | Who answers port 502 on AlphaRTU2TCP's WiFi address (needs a restart) | *Auto*: relay to the inverter's own Modbus TCP if it has one, otherwise answer over RS485.  *RS485 only*, *Inverter's own* | Nothing on port 502 |
| **TCP writes** | The Modbus TCP server, live | Clients may write (functions 06 / 16) | Read-only |

The RS485 side - the panel, the clock sync, and Modbus TCP over RS485 - doesn't depend on the Ethernet bridge or the cloud at all.  Relaying to an inverter's own Modbus TCP connects from AlphaRTU2TCP's own address, so it needs no routing and works with the cloud off.  Change `BRIDGE_IP` in `include/config.h` if `192.168.50.x` is already used at home.  No W5500?  Turn the bridge off - Modbus TCP works without it.  AlphaCloud keeps days of readings in the inverter and uploads them when it reconnects.

**What a SMILE-B3 does in each state** (tested):

| Inverter sees | How it gets there | RS485 | DB9 power |
|---|---|---|---|
| Online | Bridge on, cloud on, internet up | ✓ | steady |
| A network that leads nowhere | Bridge on and *cloud off* - **or your internet is down** | ✗ silent ~7 minutes after the inverter resets its own link; back ~15s after its link next comes up with the internet available | steady |
| No network | Bridge off / no W5500 | ✓ | ✓ (cycled once, on the first evening - see [Power](#power)) |

**If your internet goes down** (broadband outage) while WiFi stays up, the inverter is in the middle row: after about 7 minutes a SMILE-B3 stops answering RS485, so Modbus TCP over RS485, Home Assistant and the panel's live readings stop until the internet is back - and then recover by themselves.  (The panel's menus, AlphaRTU2TCP's own WiFi and the inverter's normal operation are unaffected; the inverter keeps running its schedule.)  Ways to live with it:
- **Accept it** for short outages: everything recovers on its own once the internet returns.
- **Power from USB or 5V and turn the bridge off** for a build that never depends on the internet (no cloud).
- *An idea, not built:* what revives it is the inverter's **Ethernet link coming back up** - RS485 answered about 15 seconds after the link returned, before the inverter even had an address - while taking the link away for 13 minutes did nothing.  So a watchdog that briefly drops and restores the inverter's link every few minutes while the internet is down might keep RS485 alive through an outage.  Not built yet: it needs a test with the internet off for longer.

# Logs, updates and safe mode
- **Network log:** everything the serial monitor shows is also on port 23.  `nc AlphaRTU2TCP.local 23` (or the IP; PuTTY in Raw mode on Windows) shows the recent history - start-up messages included - then new lines live.  Read-only.  Each start is counted by cause (`Start #N since first flash: ... power loss, ... brownout, ... crash/watchdog`) and every 15 minutes it logs uptime, free memory and WiFi signal.  For every RS485 frame, uncomment `RTU_DEBUG_TX_RX` in `include/config.h`.
- **Updates over WiFi** after the first USB flash (see [Flashing](#flashing)).  Changing the partition table still needs USB.
- **Safe mode:** if new firmware crashes three times in a row soon after starting, AlphaRTU2TCP starts with only WiFi and OTA and the screen shows SAFE MODE.  Upload a fixed build as normal.

# Restarting the inverter by hand
From the SMILE-B3 manual (V08, section 3) - also on the panel under *AlphaRTU2TCP → Power-cycle help*:
- **Off:** backup AC breaker off → the inverter's 80A battery switch off → hold each battery's button until its LED goes out → grid AC breaker off.
- **On:** grid AC breaker on → PV inverter isolator on → hold each battery's button until its LED lights → 80A battery switch on → backup AC breaker on.
- In an emergency, wait 15 minutes before opening any cover.  AlphaRTU2TCP restarts by itself when its power returns.

# Troubleshooting
| Symptom | Check |
|---|---|
| Screen blank | It sleeps after the timeout - press any key.  Otherwise SDA/SCL; the log says `OLED not found` |
| Board won't start after wiring | Nothing may pull GPIO12 high (only the SET switch to COM belongs there); nothing on GPIO2 |
| Restarts every ~75s, `reset reason: power on` | The inverter is cycling the DB9 power (seen once, on the first evening).  Connect the LAN through the bridge with the cloud on (that stopped it), or power from USB / 5V - see [docs/issues-encountered.md](docs/issues-encountered.md) |
| Everything reads "unavailable"; log shows `RS485: inverter not answering` | The inverter has stopped answering RS485.  Seen on a SMILE-B3 with *Inverter cloud* off - turn it back on.  Otherwise A+/B− and the RJ45 pins |
| Restarts as WiFi starts, `reset reason: brownout` | The 3.3V supply sags: short, thick wires from the buck straight to the ESP32; the capacitors at the ESP32.  A board that does it even on USB with nothing attached has a faulty regulator |
| Inverter offline / NO-RSP | A+/B− (swap if unsure), the RJ45 pins, address 85.  On a SMILE 5, Modbus enabled on its display.  After changing the inverter's own Modbus address or baud rate, restart AlphaRTU2TCP so it searches again |
| No `E` / "no link" with the W5500 | Use a crossover adapter or cable - a straight cable gives no link |
| Ethernet "no Ethernet" | The W5500 didn't answer: SCK/MISO/MOSI/CS and 3.3V, or lower `W5500_SPI_MHZ` |
| A Modbus TCP single write fails on another gateway | AlphaESS inverters may ignore function 06 - use 16 (AlphaRTU2TCP converts for you) |
| OTA fails | Try the IP target (`esp32-ota-ip`); retry once - WiFi at the inverter can be patchy; `Authentication Failed` means a different `OTA_PASSWORD` |

# Help wanted: an inverter with its own Modbus TCP
AlphaRTU2TCP can relay to an inverter's own Modbus TCP server (*Connections → Modbus TCP → Auto*), but neither inverter it has been tested on has one - the SMILE-B3 and a SMILE 5 both answer only on RS485 - so that path has only been tested against a stand-in server.  If your AlphaESS inverter answers Modbus TCP on its LAN port and you can try it, please let me know how it went: open a GitHub issue, or email daniel@mydan.com.

# Licence and thanks
GPL-3.0, as Alpha2MQTT - see `LICENSE.txt`.  (c) Daniel Young.

Register details from AlphaESS's Modbus register list (V1.23 and V1.39) and dispatch guide (V1.0), checked against a real SMILE-B3.  Thanks to the AlphaESS DE team, and to the ha-alphaess-modbus and alphaess-modbus-controller projects for documenting dispatch behaviour on real systems.

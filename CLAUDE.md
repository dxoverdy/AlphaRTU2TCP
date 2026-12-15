# AlphaRTU2TCP - notes for development

Start with README.md for what the device does, the hardware, wiring and flashing.  This file is
the background a developer (or AI assistant) needs that the README doesn't cover.

## Status (2026-12-15)
- Compiles cleanly (`pio run -e esp32`, -Wall -Wextra, no warnings).  **Nothing has run on real
  hardware yet.**  Host-side checks were done with throwaway harnesses (see Testing).
- Least certain part: `EthBridge.cpp` (W5500 as a DHCP *server* + NAT out over WiFi).  It follows
  ESP-IDF APIs but differs from the stock example (which NATs a WiFi AP behind Ethernet).
- Bench-test order: (1) ESP32 + OLED + buttons on USB; (2) add RS485 to the inverter - Overview
  fills; (3) add W5500 + inverter LAN - Network page shows link and inverter IP 192.168.50.2, cloud
  keeps reporting; (4) move to DB9 power via the buck; then an OTA upload.  Bridge log lines start
  `Bridge:`, gateway lines `Modbus TCP:`.

## Where it came from
Split out of Alpha2MQTT (github.com/dxoverdy/Alpha2MQTT) in Dec 2026.  Alpha2MQTT stays the MQTT
product (named, scaled values); this project is a thin Modbus TCP gateway + cloud bridge + front
panel, leaving the register map to Modbus TCP clients (e.g. ha-alphaess-modbus for Home Assistant,
which has a SMILE-B3 variant).  Started with fresh git history on purpose (Alpha2MQTT's old
history contains a leaked credential).  Shared code (RS485, OTA, safe mode) is duplicated between
the two repos for now; a shared PlatformIO library is the fix if that starts to hurt.

## Design decisions
- **No MQTT, no register map.**  Firmware only knows the registers the panel and dispatch need
  (`src/Alpha.h`).  Don't grow it into a second Alpha2MQTT.
- **AlphaBus** (`src/AlphaBus.cpp`) is the only way to the inverter: panel and every TCP client
  share a register cache (REGISTER_CACHE_SECONDS = 10, matching AlphaESS's own 10s refresh).
  Writes always go through and drop the written registers from the cache.
- **Pacing** (RS485_MIN_COMMAND_INTERVAL_MS) is off by default.  AlphaESS's V1.23 register PDF
  says commands need > 300ms between them; the developer's SMILE-B3 never needed it.
- **Modbus TCP mode `automatic`:** gateway starts at boot (works without the Ethernet bridge);
  when the inverter gets a DHCP lease its own port 502 is probed with a real read; if it answers,
  stop the gateway and NAT-forward 502; fall back if that later fails.  AlphaESS partner docs list
  the SMILE-B3 as having no native Modbus TCP, so expect gateway mode there.
- **Ethernet** is built on ESP-IDF directly because Arduino's `ETH` always creates a DHCP *client*
  interface.  Needs Arduino core 3.x (pioarduino 55.03.313 / core 3.3.13): core 2.0.17 has no IP
  forwarding or NAPT.
- **Dispatch** (force charge/discharge) is ONE function 0x10 write of nine registers from 0x0880,
  per AlphaESS's *Modbus/Server API Guide* (dispatch, V1.0 EN, 2022-11-11).  SOC = %/0.4 (a B3
  measures nearer 0.392).  A B3 is reported to ignore dispatch values written while dispatch is
  off - always write the whole block.  Host test: output matched the guide's example frame
  byte-for-byte including CRC (`55 10 08 80 00 09 12 ... A9 D1` for 2kW charge to 100% for 500s).
- **Gateway functions:** 03 (max 125 regs), 06, 10 only - AlphaESS's V1.23 document lists only
  these and gives no lower read limit.  The inverter's real per-read limit is untested.
- **Front panel:** first key press only wakes the screen; buttons sampled by a 10ms esp_timer so
  presses aren't lost while RS485 is busy; settings in NVS (`Settings.cpp`).
- **Pins** (`include/pins.h`) avoid strapping pins.  Never put anything with a pull-up on GPIO12.
  GPIO34/35 (SET/BACK) need external 10k pull-ups.
- **Power:** inverter DB9 pin 9 (+5.9V, stiff supply) / pin 5 GND -> 500mA polyfuse -> buck at
  3.3V -> ESP32 3V3 pin.  Don't connect USB at the same time.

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

## Next ideas
- Alerts page on the panel (system/battery/inverter fault registers) like a SMILE 5's display.
- Gateway: coalesce adjacent client reads; measure real throughput with HA polling.
- Proper unit tests as above.

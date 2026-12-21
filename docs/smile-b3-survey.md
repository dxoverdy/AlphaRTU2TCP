# SMILE-B3 register survey and live tests

What a real Storion SMILE-B3 returns over Modbus, tested through AlphaRTU2TCP on 2026-12-16, and what
that means for anyone writing a Modbus TCP integration (Home Assistant or otherwise).  AlphaESS's
documents disagree with each other and with the hardware in places; everything here was checked on
the inverter, against AlphaCloud's own figures where possible.

The system: SMILE-B3 (3kW rated, 60A), EMS V1.03.80Q, inverter V12.02 / ARM V01.05, 4 × M4856-P
batteries (11.468kWh, BMS V1.67), AC-coupled 5kWp PV, UK G99.  Serial numbers are redacted.

## The short version, for integration writers

| Topic | Use this | Not this |
|---|---|---|
| **House load** | `grid (0x0021) + inverter AC power (int16 at 0x0407) + PV meter (0x00A1)` | `grid + battery (0x0126) + PV`: counts the inverter's conversion loss (≈5-9%) as load whenever the battery is busy - 886W instead of ~700W while charging at 3kW |
| **Inverter power 0x0406 / 0x040C** | **signed 16-bit in the low register** (0x0407 / 0x040D); the high register is always 0000 | a signed 32-bit value - negative numbers come out as 65,000-odd |
| **Grid current** | `power ÷ voltage` (0x001B ÷ 0x0014) | 0x0017 - always 0 on a B3 |
| **Grid voltage 0x0014** | 0.1V/bit (2417 = 241.7V) | 1V/bit as listed |
| **Inverter frequency 0x041C** | 0.01Hz/bit | 0.1Hz/bit as listed |
| **Cell voltage 0x0107/0x010A** | 0.01V/bit (321 = 3.21V) | 0.001V/bit as listed |
| **Cell temperature 0x010D/0x0110** | 0.1°C/bit | 0.001 as listed |
| **Inverter temperature 0x0435** | 0.01°C/bit (2620 = 26.2°C) | 0.1 as listed |
| **Dispatch reactive power 0x0883-4** | 32000 (= none) | 0 (the guide's example) - see below |
| **Max power** | the inverter caps at ~2,980W battery-side / ~2,800W AC (60A) whatever you ask | the battery's own 5,140W (0x012C/D) |

Not available from a B3 at all: meter current, reactive / apparent power and power factor (all 0),
battery state of health and remaining time (0),
battery serial numbers, "maximum grid charging power", tariff and away-mode settings (cloud only).

## Dispatch, tested

One function 0x10 write of nine registers from 0x0880 (`status, power hi, power lo, reactive hi,
reactive lo, mode, SOC, time hi, time lo`).  Mode 2 = charge or discharge to a target SOC.

**Charge 3000W for 120s** - sent `55 10 08 80 00 09 12 00 01 00 00 71 48 00 00 00 00 00 02 00 FA 00 00 00 78`
(as Modbus TCP, after the 6-byte header), reply `55 10 08 80 00 09`.

| | Before | During | After |
|---|---|---|---|
| Battery (DC) | 0W | -2,730W | 0W |
| Inverter AC (0x0407) | -9W | -2,912W | -8W |
| Grid | +573W | +3,580W | +574W |

Grid rose by ~3,000W; ~2,730W reached the battery.  The inverter ended the dispatch on time by
itself and reset the block to `0, 0, 32000, 0, 32000, 0, 0, 0, 0`.

**Discharge for 60s at increasing requests** (house load ~2,300W at the time, so exports start above that):

| Requested | Battery (DC) | Inverter AC | Battery current | Grid |
|---|---|---|---|---|
| 1,000W | +960W | +929W | 18.6A | +1,390W (import) |
| 2,000W | +1,960W | +1,873W | 38.4A | +393W |
| 3,000W | +2,982W | +2,805W | 58.9A | -540W (export) |
| 4,000W | +2,980W | +2,800W | 59.0A | -535W |
| 5,000W | +2,974W | +2,800W | 59.0A | -520W |
| 6,000W | +2,970W | +2,785W | 59.1A | -495W |

Asking for more than the rating is safe: the inverter holds the battery at its 60A / ~3kW limit.
This confirms the Alpha2MQTT README's note that requests above the system's capability are limited.

**Things to know:**

- **Reaching the target SOC does not end the dispatch.**  A charge to 15% (SOC register 38) stopped
  charging at 14.4% after ~10 minutes, but dispatch stayed on (0x0880 = 1) until the 1,500s timer
  ran out - and for those 14 minutes the battery sat idle at 0W while the house drew ~2.5kW from the
  grid.  Either set the time to roughly what the charge needs, or watch the SOC and write 0 to
  0x0880 when it is reached.
- **Target 38 (15% at 0.4%/bit) stopped at a reported 14.4%**, i.e. ~0.38%/bit on this B3.
- **The SOC register lags.**  It stayed at 14.4% through nine minutes of discharge tests (roughly
  0.4kWh, ~3.5%).  Don't use it for tight, minute-by-minute control.
- **Reactive power** (0x0883-4): the dispatch guide's text and example say 0, but its own register
  table and the V1.23 list say "Offset 32000", and the inverter parks it at 32000 when idle.  A B3
  ignores it (no difference between 0 and 32000; its meter reports no reactive power), so 32000 is
  the safe "none" for any model that acts on it.

## More findings (2026-12-17)

- **No native Modbus TCP.**  With the inverter on the LAN (192.168.50.2), a real register read on
  its port 502 got no answer, three times.  A SMILE-B3 needs a gateway.
- **Reads of up to 125 registers work** (the Modbus maximum): 125 registers in ~306ms, so about
  2.4ms per register plus ~10ms per request.  Read in large blocks.
- **The system clock** (0x0740-0x0742): read all three together so they're from the same moment
  (single-register reads return data too - the raw replies in the table below show `1a 0c` etc.;
  an earlier note here said they read 0, which was a decoding slip):
  `1A0C 1112 0521` = 26-12-17 18:05:33 (one byte each: YY MM, DD HH, mm ss).  It was 4m08s slow.
- **Time-period minutes exist** after the V1.23 list ends, and match AlphaCloud exactly:

  | Register | Meaning | Read |
  |---|---|---|
  | 0x085A / 0x085B | discharge period 1, start / stop minute | 15 / 0 (06:15-12:00) |
  | 0x085C / 0x085D | discharge period 2, start / stop minute | 0 / 0 |
  | 0x085E / 0x085F | charge period 1, start / stop minute | 30 / 30 (00:30-07:30) |
  | 0x0860 / 0x0861 | charge period 2, start / stop minute | 0 / 0 |

  The hours are in 0x0851-0x0854 (discharge) and 0x0856-0x0859 (charge).
- **Function 06 (write single register) gets no answer at all** - every 06 write timed out, every
  function 16 write worked, as AlphaESS's dispatch guide implies ("the function code for writing is
  0x10").  AlphaRTU2TCP turns 06 into a one-register 16.  With that, G99 -> G98 -> G99 worked: the
  grid code changed to 20 and back, and none of the other 27 safety registers changed (G98 and
  G99 Type A share protection settings).
- **Every dispatch mode, tested at night** (60s each, power as written to 0x0881-2):

  | Mode | Power | Result |
  |---|---|---|
  | 1 PV-only charging | 0 | battery idle (no discharge, no solar to charge from) |
  | 3 Load following | +1000 | discharged up to 1000W, following the house load below that |
  | 4 Maximise output | 0 | discharged at full rate (~2,985W), exporting what the house didn't use |
  | 5 Normal + limit | +500 | held at ~460W even with the house drawing 750W |
  | 6 Optimise consumption | 0 | no solar at night, so charged from the grid at full rate |
  | 7 Charge from grid | 0 | charged from the grid at full rate (~2,730W) |
  | 19 No battery charge | -1000 | covered the house, never charged (the cap needs solar to show) |

  So for modes 3 and 5 the power is a discharge limit, written above 32000.
- **The same modes with solar** (2026-12-19, 11:00-11:21, PV 0.6-2.0kW, house ~0.5kW, SOC ~75%;
  the readings after 11:16 are from the coherent power set - see AlphaBus.cpp):

  | Mode | Power | Result |
  |---|---|---|
  | normal | - | battery charged with the spare solar, grid within +-75W of zero |
  | 1 PV-only charging | 0 | battery stayed at 0W; all spare solar (up to ~1kW) exported |
  | 1 PV-only charging | -1500 | charged with the spare solar (250-950W), grid ~0: the power is the charge limit |
  | 3 Load following | +1000 | charged from spare solar up to ~1000W (976W with 1.2kW spare), rest exported |
  | 4 Maximise output | 0 | battery +2,980W, grid -4,150W: battery and solar all exported |
  | 5 Normal + limit | +500 | charged at ~490W with 1.3kW spare, the rest exported: the limit works both ways |
  | 6 Optimise consumption | 0 | battery charged at 2,720W throughout; grid import fell as solar rose (2.8kW -> 1.6kW) |
  | 19 No battery charge | -300 | battery 0W, 1.4kW of spare solar exported; -200 earlier, with the cooker on, discharged to cover the house |

- **The solar CT reads the right way round** on Dan's system (PV positive, and grid + inverter + PV
  gives a sensible house load).  Its direction (and the grid CT's) is a switch in AlphaESS's cloud
  (*Advanced Settings: PV / Grid Meter Reversed*); the register behind it isn't in the documents yet.
- **House load needs the three powers from the same moment.**  Read one at a time from a 10s cache,
  each could be a different age: with the battery swinging +-600W the sum showed -2,210W and +3,482W
  for a ~500W house.  AlphaRTU2TCP now refreshes grid, PV meter, battery and inverter power (and the
  PV strings) as one set.
- **"A network but no internet" silences RS485 after ~7 minutes - by the inverter's own timer.**
  Tested twice (2026-12-17 with Home Assistant polling, 2026-12-19 with only a light probe): RS485
  stopped 6m53s and 6m55s after AlphaRTU2TCP stopped routing the inverter's traffic, so it is
  time-based, not a count of requests.  The 2026-12-19 run, from the moment the cloud went:
  - 6m24s: the inverter took its own Ethernet link down, up again 4s later (6m28s), and asked for
    an address again (6m45s) - the EMS restarting its network side.
  - 6m48s last RS485 reply; 6m55s onwards nothing, at any baud rate.
  - Taking the inverter's link away completely (bridge off) did **not** bring it back in 13
    minutes, and the DB9 power cycling did not start in that time either.
  - **Giving the link back** (bridge on, internet on) brought RS485 back **about 15 seconds later -
    before the inverter had even been given an address**.  So the link coming up revives it, not
    the cloud.  The same applies to a broadband outage: the inverter can't tell it from this.
- **Network settings (0x0808-0x080E) are accepted but not applied while running.**  Writing
  static 192.168.50.99 got a normal reply, but the registers kept showing the live DHCP lease
  (192.168.50.2) and the inverter's LAN didn't change (no link drop, no new DHCP request).  It may
  only apply them when the EMS restarts.  Set back to DHCP (accepted) straight after.
- **The battery won't discharge below the backup reserve** (0x0850, 11% here) in any dispatch
  mode: modes 3, 4 and 5 left it idle at 10.4%.
- **Registers outside the list answer too** (0x0200 returned a value) rather than with an exception,
  within the inverter's own range; far outside it (0xFFFD/0xFFFE) there's no answer at all.
- **A dispatch survives a gateway restart**: a 240s, 3000W charge kept charging while
  AlphaRTU2TCP restarted 60s in, and ended on the inverter's own timer at 241s.
- **The DB9 dongle port was power-cycled by the EMS** (~75s on, 5-8s off) on the first evening,
  with the dongle just removed and no network; it stopped once the inverter was online through the
  bridge.  It was never reproduced afterwards - not with hours of no network, nor with the original
  dongle put back and swapped out again - so it is treated as a one-off fault state.  Details and
  possible causes: [issues-encountered.md](issues-encountered.md).

## Matches with AlphaCloud

| AlphaCloud | Register | Read | |
|---|---|---|---|
| EMS firmware V1.03.80Q | 0x074B-0x074D | 1, 3, 80 | ✓ |
| Inverter firmware V12.02 / ARM V01.05 | 0x0640 / 0x0645 | V12.02 / V01.05 | ✓ |
| BMS V1.67, 4 × M4856-P | 0x0116, 0x0118, 0x011A | 167, 4, 24 | ✓ |
| 11.468kWh | 0x0119 | 11.4 (0.1kWh/bit) | ✓ |
| Safety G99 | 0x1000 | 16 | ✓ |
| AC / DC-coupled PV 5.00 / 0.00kWp | 0x0803 / 0x0801 | 5000W / 0 | ✓ |
| Max feed-in factor 100 | 0x0800 | 100% | ✓ |
| Backup reserve 11%, charge cut-off 100% | 0x0850 / 0x0855 | 11 / 100 | ✓ |
| Charge period control on, discharge off | 0x084F | 1 | ✓ |
| Charge 00:30-07:30, discharge 06:15-12:00 | hours 0x0856-7, 0x0851-2; minutes 0x085E-F, 0x085A-B | 0:30-7:30, 6:15-12:00 | ✓ (minutes found later - see More findings) |
| PV total 23,735.9kWh | 0x0092, 0x08D2 | 23,735.9 | ✓ |

## Every register

Read one at a time with function 03 over Modbus TCP (`tools/register_survey.py`, read-only), using
the register list in Alpha2MQTT's `src/Definitions.h` (AlphaESS V1.23).  *Sent* and *received* are
the Modbus frame after the Modbus TCP header - the same bytes as on RS485, less the CRC.  Values use
the list's scaling; the notes column gives the correct scaling where the hardware disagrees.  The
system was at 10% SOC, idle, at night.

| Reg | Name | Sent | Received | Value | Notes |
|---|---|---|---|---|---|
| `0000` | GRID_METER_RW_GRID_METER_CT_ENABLE | `` | `` | no reply (board restarting - read fine on retry) |  |
| `0001` | GRID_METER_RW_GRID_METER_CT_RATE | `` | `` | no reply (board restarting - read fine on retry) |  |
| `0010` | GRID_METER_R_TOTAL_ENERGY_FEED_TO_GRID_1 | `55 03 00 10 00 02` | `55 03 04 00 10 db 13` | 11046.6 kWh |  |
| `0012` | GRID_METER_R_TOTAL_ENERGY_CONSUMED_FROM_GRID_1 | `55 03 00 12 00 02` | `55 03 04 00 1e a2 30` | 20076 kWh |  |
| `0014` | GRID_METER_R_VOLTAGE_OF_A_PHASE | `55 03 00 14 00 01` | `55 03 02 09 71` | 2417 V | 0.1V/bit on a B3 (raw 2417 = 241.7V); the list says 1V |
| `0015` | GRID_METER_R_VOLTAGE_OF_B_PHASE | `55 03 00 15 00 01` | `55 03 02 00 00` | 0 V |  |
| `0016` | GRID_METER_R_VOLTAGE_OF_C_PHASE | `55 03 00 16 00 01` | `55 03 02 00 00` | 0 V |  |
| `0017` | GRID_METER_R_CURRENT_OF_A_PHASE | `55 03 00 17 00 01` | `55 03 02 00 00` | 0 A | always 0 on a B3 - derive I = P / V |
| `0018` | GRID_METER_R_CURRENT_OF_B_PHASE | `55 03 00 18 00 01` | `55 03 02 00 00` | 0 A |  |
| `0019` | GRID_METER_R_CURRENT_OF_C_PHASE | `55 03 00 19 00 01` | `55 03 02 00 00` | 0 A |  |
| `001A` | GRID_METER_R_FREQUENCY | `55 03 00 1a 00 01` | `55 03 02 13 7c` | 49.88 Hz |  |
| `001B` | GRID_METER_R_ACTIVE_POWER_OF_A_PHASE_1 | `55 03 00 1b 00 02` | `55 03 04 00 00 02 a1` | 673 W |  |
| `001D` | GRID_METER_R_ACTIVE_POWER_OF_B_PHASE_1 | `55 03 00 1d 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `001F` | GRID_METER_R_ACTIVE_POWER_OF_C_PHASE_1 | `55 03 00 1f 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `0021` | GRID_METER_R_TOTAL_ACTIVE_POWER_1 | `55 03 00 21 00 02` | `55 03 04 00 00 02 a3` | 675 W |  |
| `0023` | GRID_METER_R_REACTIVE_POWER_OF_A_PHASE_1 | `55 03 00 23 00 02` | `55 03 04 00 00 00 00` | 0 var | not measured on a B3 (all reactive, apparent and power-factor registers read 0) |
| `0025` | GRID_METER_R_REACTIVE_POWER_OF_B_PHASE_1 | `55 03 00 25 00 02` | `55 03 04 00 00 00 00` | 0 var |  |
| `0027` | GRID_METER_R_REACTIVE_POWER_OF_C_PHASE_1 | `55 03 00 27 00 02` | `55 03 04 00 00 00 00` | 0 var |  |
| `0029` | GRID_METER_R_TOTAL_REACTIVE_POWER_1 | `55 03 00 29 00 02` | `55 03 04 00 00 00 00` | 0 var |  |
| `002B` | GRID_METER_R_APPARENT_POWER_OF_A_PHASE_1 | `55 03 00 2b 00 02` | `55 03 04 00 00 00 00` | 0 VA |  |
| `002D` | GRID_METER_R_APPARENT_POWER_OF_B_PHASE_1 | `55 03 00 2d 00 02` | `55 03 04 00 00 00 00` | 0 VA |  |
| `002F` | GRID_METER_R_APPARENT_POWER_OF_C_PHASE_1 | `55 03 00 2f 00 02` | `55 03 04 00 00 00 00` | 0 VA |  |
| `0031` | GRID_METER_R_TOTAL_APPARENT_POWER_1 | `55 03 00 31 00 02` | `55 03 04 00 00 00 00` | 0 VA |  |
| `0033` | GRID_METER_R_POWER_FACTOR_OF_A_PHASE | `55 03 00 33 00 01` | `55 03 02 00 00` | 0 |  |
| `0034` | GRID_METER_R_POWER_FACTOR_OF_B_PHASE | `55 03 00 34 00 01` | `55 03 02 00 00` | 0 |  |
| `0035` | GRID_METER_R_POWER_FACTOR_OF_C_PHASE | `55 03 00 35 00 01` | `55 03 02 00 00` | 0 |  |
| `0036` | GRID_METER_R_TOTAL_POWER_FACTOR | `55 03 00 36 00 01` | `55 03 02 00 00` | 0 |  |
| `0080` | PV_METER_RW_PV_METER_CT_ENABLE | `55 03 00 80 00 01` | `55 03 02 00 00` | 0 |  |
| `0081` | PV_METER_RW_PV_METER_CT_RATE | `55 03 00 81 00 01` | `55 03 02 00 00` | 0 |  |
| `0090` | PV_METER_R_TOTAL_ENERGY_FEED_TO_GRID_1 | `55 03 00 90 00 02` | `55 03 04 00 00 00 03` | 0.03 kWh |  |
| `0092` | PV_METER_R_TOTAL_ENERGY_CONSUMED_FROM_GRID_1 | `55 03 00 92 00 02` | `55 03 04 00 24 37 d6` | 23735.9 kWh |  |
| `0094` | PV_METER_R_VOLTAGE_OF_A_PHASE | `55 03 00 94 00 01` | `55 03 02 09 71` | 2417 V | 0.1V/bit, as 0x0014 |
| `0095` | PV_METER_R_VOLTAGE_OF_B_PHASE | `55 03 00 95 00 01` | `55 03 02 00 00` | 0 V |  |
| `0096` | PV_METER_R_VOLTAGE_OF_C_PHASE | `55 03 00 96 00 01` | `55 03 02 00 00` | 0 V |  |
| `0097` | PV_METER_R_CURRENT_OF_A_PHASE | `55 03 00 97 00 01` | `55 03 02 00 00` | 0 A | always 0 on a B3 |
| `0098` | PV_METER_R_CURRENT_OF_B_PHASE | `55 03 00 98 00 01` | `55 03 02 00 00` | 0 A |  |
| `0099` | PV_METER_R_CURRENT_OF_C_PHASE | `55 03 00 99 00 01` | `55 03 02 00 00` | 0 A |  |
| `009A` | PV_METER_R_FREQUENCY | `55 03 00 9a 00 01` | `55 03 02 13 7d` | 49.89 Hz |  |
| `009B` | PV_METER_R_ACTIVE_POWER_OF_A_PHASE_1 | `55 03 00 9b 00 02` | `55 03 04 00 00 00 0b` | 11 W |  |
| `009D` | PV_METER_R_ACTIVE_POWER_OF_B_PHASE_1 | `55 03 00 9d 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `009F` | PV_METER_R_ACTIVE_POWER_OF_C_PHASE_1 | `55 03 00 9f 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `00A1` | PV_METER_R_TOTAL_ACTIVE_POWER_1 | `55 03 00 a1 00 02` | `55 03 04 00 00 00 0d` | 13 W |  |
| `00A3` | PV_METER_R_REACTIVE_POWER_OF_A_PHASE_1 | `55 03 00 a3 00 02` | `55 03 04 00 00 00 00` | 0 var |  |
| `00A5` | PV_METER_R_REACTIVE_POWER_OF_B_PHASE_1 | `55 03 00 a5 00 02` | `55 03 04 00 00 00 00` | 0 var |  |
| `00A7` | PV_METER_R_REACTIVE_POWER_OF_C_PHASE_1 | `55 03 00 a7 00 02` | `55 03 04 00 00 00 00` | 0 var |  |
| `00A9` | PV_METER_R_TOTAL_REACTIVE_POWER_1 | `55 03 00 a9 00 02` | `55 03 04 00 00 00 00` | 0 var |  |
| `00AB` | PV_METER_R_APPARENT_POWER_OF_A_PHASE_1 | `55 03 00 ab 00 02` | `55 03 04 00 00 00 00` | 0 VA |  |
| `00AD` | PV_METER_R_APPARENT_POWER_OF_B_PHASE_1 | `55 03 00 ad 00 02` | `55 03 04 00 00 00 00` | 0 VA |  |
| `00AF` | PV_METER_R_APPARENT_POWER_OF_C_PHASE_1 | `55 03 00 af 00 02` | `55 03 04 00 00 00 00` | 0 VA |  |
| `00B1` | PV_METER_R_TOTAL_APPARENT_POWER_1 | `55 03 00 b1 00 02` | `55 03 04 00 00 00 00` | 0 VA |  |
| `00B3` | PV_METER_R_POWER_FACTOR_OF_A_PHASE | `55 03 00 b3 00 01` | `55 03 02 00 00` | 0 |  |
| `00B4` | PV_METER_R_POWER_FACTOR_OF_B_PHASE | `55 03 00 b4 00 01` | `55 03 02 00 00` | 0 |  |
| `00B5` | PV_METER_R_POWER_FACTOR_OF_C_PHASE | `55 03 00 b5 00 01` | `55 03 02 00 00` | 0 |  |
| `00B6` | PV_METER_R_TOTAL_POWER_FACTOR | `55 03 00 b6 00 01` | `55 03 02 00 00` | 0 |  |
| `0100` | BATTERY_HOME_R_VOLTAGE | `55 03 01 00 00 01` | `55 03 02 02 02` | 51.4 V |  |
| `0101` | BATTERY_HOME_R_CURRENT | `55 03 01 01 00 01` | `55 03 02 00 00` | 0 A |  |
| `0102` | BATTERY_HOME_R_SOC | `55 03 01 02 00 01` | `55 03 02 00 64` | 100 | 0.1%/bit (raw 100 = 10.0%) |
| `0103` | BATTERY_HOME_R_STATUS | `55 03 01 03 00 01` | `55 03 02 01 01` | 257 | bit field, meaning not documented in V1.23 |
| `0104` | BATTERY_HOME_R_RELAY_STATUS | `55 03 01 04 00 01` | `55 03 02 00 03` | 3 |  |
| `0105` | BATTERY_HOME_R_PACK_ID_OF_MIN_CELL_VOLTAGE | `55 03 01 05 00 01` | `55 03 02 00 04` | 0.004 V | pack number (not a voltage) |
| `0106` | BATTERY_HOME_R_CELL_ID_OF_MIN_CELL_VOLTAGE | `55 03 01 06 00 01` | `55 03 02 00 01` | 0.001 V | cell number |
| `0107` | BATTERY_HOME_R_MIN_CELL_VOLTAGE | `55 03 01 07 00 01` | `55 03 02 01 41` | 0.321 V | 0.01V/bit on a B3 (raw 321 = 3.21V); the list says 0.001V |
| `0108` | BATTERY_HOME_R_PACK_ID_OF_MAX_CELL_VOLTAGE | `55 03 01 08 00 01` | `55 03 02 00 01` | 0.001 V | pack number |
| `0109` | BATTERY_HOME_R_CELL_ID_OF_MAX_CELL_VOLTAGE | `55 03 01 09 00 01` | `55 03 02 00 0c` | 0.012 V | cell number |
| `010A` | BATTERY_HOME_R_MAX_CELL_VOLTAGE | `55 03 01 0a 00 01` | `55 03 02 01 41` | 0.321 V | 0.01V/bit, as 0x0107 |
| `010B` | BATTERY_HOME_R_PACK_ID_OF_MIN_CELL_TEMPERATURE | `55 03 01 0b 00 01` | `55 03 02 00 03` | 0.003 D | pack number |
| `010C` | BATTERY_HOME_R_CELL_ID_OF_MIN_CELL_TEMPERATURE | `55 03 01 0c 00 01` | `55 03 02 00 02` | 0.002 D | cell number |
| `010D` | BATTERY_HOME_R_MIN_CELL_TEMPERATURE | `55 03 01 0d 00 01` | `55 03 02 00 d2` | 0.21 D | 0.1°C/bit (raw 210 = 21.0°C); the list says 0.001 |
| `010E` | BATTERY_HOME_R_PACK_ID_OF_MAX_CELL_TEMPERATURE | `55 03 01 0e 00 01` | `55 03 02 00 01` | 0.001 D | pack number |
| `010F` | BATTERY_HOME_R_CELL_ID_OF_MAX_CELL_TEMPERATURE | `55 03 01 0f 00 01` | `55 03 02 00 02` | 0.002 D | cell number |
| `0110` | BATTERY_HOME_R_MAX_CELL_TEMPERATURE | `55 03 01 10 00 01` | `55 03 02 00 f0` | 0.24 D | 0.1°C/bit, as 0x010D |
| `0111` | BATTERY_HOME_R_MAX_CHARGE_CURRENT | `55 03 01 11 00 01` | `55 03 02 03 e6` | 99.8 A |  |
| `0112` | BATTERY_HOME_R_MAX_DISCHARGE_CURRENT | `55 03 01 12 00 01` | `55 03 02 03 e6` | 99.8 A |  |
| `0113` | BATTERY_HOME_R_CHARGE_CUT_OFF_VOLTAGE | `55 03 01 13 00 01` | `55 03 02 02 40` | 57.6 V |  |
| `0114` | BATTERY_HOME_R_DISCHARGE_CUT_OFF_VOLTAGE | `55 03 01 14 00 01` | `55 03 02 01 e0` | 48 V |  |
| `0115` | BATTERY_HOME_R_BMU_SOFTWARE_VERSION | `55 03 01 15 00 01` | `55 03 02 00 00` | 0 |  |
| `0116` | BATTERY_HOME_R_LMU_SOFTWARE_VERSION | `55 03 01 16 00 01` | `55 03 02 00 a7` | 167 |  |
| `0117` | BATTERY_HOME_R_ISO_SOFTWARE_VERSION | `55 03 01 17 00 01` | `55 03 02 00 00` | 0 |  |
| `0118` | BATTERY_HOME_R_BATTERY_NUMBER | `55 03 01 18 00 01` | `55 03 02 00 04` | 4 |  |
| `0119` | BATTERY_HOME_R_BATTERY_CAPACITY | `55 03 01 19 00 01` | `55 03 02 00 72` | 11.4 kWh |  |
| `011A` | BATTERY_HOME_R_BATTERY_TYPE | `55 03 01 1a 00 01` | `55 03 02 00 18` | 24 | 24 = M4856-P |
| `011B` | BATTERY_HOME_R_BATTERY_SOH | `55 03 01 1b 00 01` | `55 03 02 00 00` | 0 | not reported on a B3 (0) |
| `011C` | BATTERY_HOME_R_BATTERY_WARNING_1 | `55 03 01 1c 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `011E` | BATTERY_HOME_R_BATTERY_FAULT_1 | `55 03 01 1e 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `0120` | BATTERY_HOME_R_BATTERY_CHARGE_ENERGY_1 | `55 03 01 20 00 02` | `55 03 04 00 01 fc 9f` | 13020.7 kWh |  |
| `0122` | BATTERY_HOME_R_BATTERY_DISCHARGE_ENERGY_1 | `55 03 01 22 00 02` | `55 03 04 00 01 e3 37` | 12370.3 kWh |  |
| `0124` | BATTERY_HOME_R_BATTERY_ENERGY_CHARGE_FROM_GRID_1 | `55 03 01 24 00 02` | `55 03 04 00 01 a7 02` | 10829 kWh |  |
| `0126` | BATTERY_HOME_R_BATTERY_POWER | `55 03 01 26 00 01` | `55 03 02 00 00` | 0 W |  |
| `0127` | BATTERY_HOME_R_BATTERY_REMAINING_TIME | `55 03 01 27 00 01` | `55 03 02 00 00` | 0 minute | not reported on a B3 (0) |
| `0128` | BATTERY_HOME_R_BATTERY_IMPLEMENTATION_CHARGE_SOC | `55 03 01 28 00 01` | `55 03 02 00 00` | 0 |  |
| `0129` | BATTERY_HOME_R_BATTERY_IMPLEMENTATION_DISCHARGE_SOC | `55 03 01 29 00 01` | `55 03 02 00 00` | 0 |  |
| `012A` | BATTERY_HOME_R_BATTERY_REMAINING_CHARGE_SOC | `55 03 01 2a 00 01` | `55 03 02 00 00` | 0 |  |
| `012B` | BATTERY_HOME_R_BATTERY_REMAINING_DISCHARGE_SOC | `55 03 01 2b 00 01` | `55 03 02 00 00` | 0 |  |
| `012C` | BATTERY_HOME_R_BATTERY_MAX_CHARGE_POWER | `55 03 01 2c 00 01` | `55 03 02 14 14` | 5140 W | battery's own limit (5140W); the inverter limits to 3000W |
| `012D` | BATTERY_HOME_R_BATTERY_MAX_DISCHARGE_POWER | `55 03 01 2d 00 01` | `55 03 02 14 14` | 5140 W | battery's own limit; the inverter limits to 3000W |
| `012E` | BATTERY_HOME_RW_BATTERY_MOS_CONTROL | `55 03 01 2e 00 01` | `55 03 02 00 01` | 1 | BATTERY MAIN SWITCH CONTROL - never write |
| `012F` | BATTERY_HOME_R_BATTERY_SOC_CALIBRATION | `55 03 01 2f 00 01` | `55 03 02 00 00` | 0 |  |
| `0130` | BATTERY_HOME_R_BATTERY_SINGLE_CUT_ERROR_CODE | `55 03 01 30 00 01` | `55 03 02 00 00` | 0 |  |
| `0131` | BATTERY_HOME_R_BATTERY_FAULT_1_1 | `55 03 01 31 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `0133` | BATTERY_HOME_R_BATTERY_FAULT_2_1 | `55 03 01 33 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `0135` | BATTERY_HOME_R_BATTERY_FAULT_3_1 | `55 03 01 35 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `0137` | BATTERY_HOME_R_BATTERY_FAULT_4_1 | `55 03 01 37 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `0139` | BATTERY_HOME_R_BATTERY_FAULT_5_1 | `55 03 01 39 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `013B` | BATTERY_HOME_R_BATTERY_FAULT_6_1 | `55 03 01 3b 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `013D` | BATTERY_HOME_R_BATTERY_WARNING_1_1 | `55 03 01 3d 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `013F` | BATTERY_HOME_R_BATTERY_WARNING_2_1 | `55 03 01 3f 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `0141` | BATTERY_HOME_R_BATTERY_WARNING_3_1 | `55 03 01 41 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `0143` | BATTERY_HOME_R_BATTERY_WARNING_4_1 | `55 03 01 43 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `0145` | BATTERY_HOME_R_BATTERY_WARNING_5_1 | `55 03 01 45 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `0147` | BATTERY_HOME_R_BATTERY_WARNING_6_1 | `55 03 01 47 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `0400` | INVERTER_HOME_R_VOLTAGE_L1 | `55 03 04 00 00 01` | `55 03 02 09 69` | 240.9 V |  |
| `0401` | INVERTER_HOME_R_VOLTAGE_L2 | `55 03 04 01 00 01` | `55 03 02 00 00` | 0 V |  |
| `0402` | INVERTER_HOME_R_VOLTAGE_L3 | `55 03 04 02 00 01` | `55 03 02 00 00` | 0 V |  |
| `0403` | INVERTER_HOME_R_CURRENT_L1 | `55 03 04 03 00 01` | `55 03 02 00 08` | 0.8 A | 0.1A/bit, sign follows power |
| `0404` | INVERTER_HOME_R_CURRENT_L2 | `55 03 04 04 00 01` | `55 03 02 00 00` | 0 A |  |
| `0405` | INVERTER_HOME_R_CURRENT_L3 | `55 03 04 05 00 01` | `55 03 02 00 00` | 0 A |  |
| `0406` | INVERTER_HOME_R_POWER_L1_1 | `55 03 04 06 00 02` | `55 03 04 00 00 ff f9` | 65529 W | **B3: signed 16-bit value in the LOW register (0x0407), high register always 0000** - not a sign-extended int32. Raw 0000 FFF7 = -9W. + = to the house, - = charging |
| `0408` | INVERTER_HOME_R_POWER_L2_1 | `55 03 04 08 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `040A` | INVERTER_HOME_R_POWER_L3_1 | `55 03 04 0a 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `040C` | INVERTER_HOME_R_POWER_TOTAL_1 | `55 03 04 0c 00 02` | `55 03 04 00 00 ff f9` | 65529 W | as 0x0406: int16 in 0x040D |
| `040E` | INVERTER_HOME_R_BACKUP_VOLTAGE_L1 | `55 03 04 0e 00 01` | `55 03 02 09 6d` | 241.3 V |  |
| `040F` | INVERTER_HOME_R_BACKUP_VOLTAGE_L2 | `55 03 04 0f 00 01` | `55 03 02 00 00` | 0 V |  |
| `0410` | INVERTER_HOME_R_BACKUP_VOLTAGE_L3 | `55 03 04 10 00 01` | `55 03 02 00 00` | 0 V |  |
| `0411` | INVERTER_HOME_R_BACKUP_CURRENT_L1 | `55 03 04 11 00 01` | `55 03 02 00 09` | 0.9 A |  |
| `0412` | INVERTER_HOME_R_BACKUP_CURRENT_L2 | `55 03 04 12 00 01` | `55 03 02 00 00` | 0 A |  |
| `0413` | INVERTER_HOME_R_BACKUP_CURRENT_L3 | `55 03 04 13 00 01` | `55 03 02 00 00` | 0 A |  |
| `0414` | INVERTER_HOME_R_BACKUP_POWER_L1_1 | `55 03 04 14 00 02` | `55 03 04 00 00 00 24` | 36 W |  |
| `0416` | INVERTER_HOME_R_BACKUP_POWER_L2_1 | `55 03 04 16 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `0418` | INVERTER_HOME_R_BACKUP_POWER_L3_1 | `55 03 04 18 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `041A` | INVERTER_HOME_R_BACKUP_POWER_TOTAL_1 | `55 03 04 1a 00 02` | `55 03 04 00 00 00 23` | 35 W |  |
| `041C` | INVERTER_HOME_R_FREQUENCY | `55 03 04 1c 00 01` | `55 03 02 13 7c` | 498.8 Hz | 0.01Hz/bit (raw 4988 = 49.88Hz); the list says 0.1 |
| `041D` | INVERTER_HOME_R_PV1_VOLTAGE | `55 03 04 1d 00 01` | `55 03 02 00 00` | 0 V |  |
| `041E` | INVERTER_HOME_R_PV1_CURRENT | `55 03 04 1e 00 01` | `55 03 02 00 00` | 0 A |  |
| `041F` | INVERTER_HOME_R_PV1_POWER_1 | `55 03 04 1f 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `0421` | INVERTER_HOME_R_PV2_VOLTAGE | `55 03 04 21 00 01` | `55 03 02 00 00` | 0 V |  |
| `0422` | INVERTER_HOME_R_PV2_CURRENT | `55 03 04 22 00 01` | `55 03 02 00 00` | 0 A |  |
| `0423` | INVERTER_HOME_R_PV2_POWER_1 | `55 03 04 23 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `0425` | INVERTER_HOME_R_PV3_VOLTAGE | `55 03 04 25 00 01` | `55 03 02 00 00` | 0 V |  |
| `0426` | INVERTER_HOME_R_PV3_CURRENT | `55 03 04 26 00 01` | `55 03 02 00 00` | 0 A |  |
| `0427` | INVERTER_HOME_R_PV3_POWER_1 | `55 03 04 27 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `0429` | INVERTER_HOME_R_PV4_VOLTAGE | `55 03 04 29 00 01` | `55 03 02 00 00` | 0 V |  |
| `042A` | INVERTER_HOME_R_PV4_CURRENT | `55 03 04 2a 00 01` | `55 03 02 00 00` | 0 A |  |
| `042B` | INVERTER_HOME_R_PV4_POWER_1 | `55 03 04 2b 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `042D` | INVERTER_HOME_R_PV5_VOLTAGE | `55 03 04 2d 00 01` | `55 03 02 00 00` | 0 V |  |
| `042E` | INVERTER_HOME_R_PV5_CURRENT | `55 03 04 2e 00 01` | `55 03 02 00 00` | 0 A |  |
| `042F` | INVERTER_HOME_R_PV5_POWER_1 | `55 03 04 2f 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `0431` | INVERTER_HOME_R_PV6_VOLTAGE | `55 03 04 31 00 01` | `55 03 02 00 00` | 0 V |  |
| `0432` | INVERTER_HOME_R_PV6_CURRENT | `55 03 04 32 00 01` | `55 03 02 00 00` | 0 A |  |
| `0433` | INVERTER_HOME_R_PV6_POWER_1 | `55 03 04 33 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `0435` | INVERTER_HOME_R_INVERTER_TEMP | `55 03 04 35 00 01` | `55 03 02 0a 3c` | 262 D | **0.01°C/bit** (raw 2620 = 26.2°C); the list says 0.1 |
| `0436` | INVERTER_HOME_R_INVERTER_WARNING_1_1 | `55 03 04 36 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `0438` | INVERTER_HOME_R_INVERTER_WARNING_2_1 | `55 03 04 38 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `043A` | INVERTER_HOME_R_INVERTER_FAULT_1_1 | `55 03 04 3a 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `043C` | INVERTER_HOME_R_INVERTER_FAULT_2_1 | `55 03 04 3c 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `043E` | INVERTER_HOME_R_INVERTER_TOTAL_PV_ENERGY_1 | `55 03 04 3e 00 02` | `55 03 04 00 00 00 00` | 0 kWh |  |
| `0440` | INVERTER_HOME_R_WORKING_MODE | `55 03 04 40 00 01` | `55 03 02 00 01` | 1 |  |
| `0640` | INVERTER_INFO_R_MASTER_SOFTWARE_VERSION_1 | `55 03 06 40 00 05` | `55 03 0a 56 31 32 2e 30 32 00 00 00 00` | V12.02 |  |
| `0645` | INVERTER_INFO_R_SLAVE_SOFTWARE_VERSION_1 | `55 03 06 45 00 05` | `55 03 0a 56 30 31 2e 30 35 00 00 00 00` | V01.05 |  |
| `064A` | INVERTER_INFO_R_SERIAL_NUMBER_1 | `55 03 06 4a 00 0a` | `00 9f 00 00 00 17 55 03 14 41  … (redacted)` | (redacted) | ASCII inverter serial - redacted |
| `0740` | SYSTEM_INFO_RW_SYSTEM_TIME_YEAR_MONTH | `55 03 07 40 00 01` | `55 03 02 1a 0c` | 0x1A0C (26-12) | read 0x0740-0x0742 together for one consistent time (see More findings) |
| `0741` | SYSTEM_INFO_RW_SYSTEM_TIME_DAY_HOUR | `55 03 07 41 00 01` | `55 03 02 10 15` | 0x1015 (16th, 21h) |  |
| `0742` | SYSTEM_INFO_RW_SYSTEM_TIME_MINUTE_SECOND | `55 03 07 42 00 01` | `55 03 02 07 06` | 0x0706 (07:06) |  |
| `0743` | SYSTEM_INFO_R_EMS_SN_BYTE_1_2 | `55 03 07 43 00 01` | `00 a3 00 00 00 05 55 03 02 41  … (redacted)` | (redacted) | 8 registers of ASCII (EMS serial) - redacted |
| `074B` | SYSTEM_INFO_R_EMS_VERSION_HIGH | `55 03 07 4b 00 01` | `55 03 02 00 01` | 1 |  |
| `074C` | SYSTEM_INFO_R_EMS_VERSION_MIDDLE | `55 03 07 4c 00 01` | `55 03 02 00 03` | 3 |  |
| `074D` | SYSTEM_INFO_R_EMS_VERSION_LOW | `55 03 07 4d 00 01` | `55 03 02 00 50` | 80 |  |
| `074E` | SYSTEM_INFO_R_PROTOCOL_VERSION | `55 03 07 4e 00 01` | `55 03 02 00 00` | 0 |  |
| `0800` | SYSTEM_CONFIG_RW_MAX_FEED_INTO_GRID_PERCENT | `55 03 08 00 00 01` | `55 03 02 00 64` | 100 % |  |
| `0801` | SYSTEM_CONFIG_RW_PV_CAPACITY_STORAGE_1 | `55 03 08 01 00 02` | `55 03 04 00 00 00 00` | 0 W |  |
| `0803` | SYSTEM_CONFIG_RW_PV_CAPACITY_OF_GRID_INVERTER_1 | `55 03 08 03 00 02` | `55 03 04 00 00 13 88` | 5000 W |  |
| `0805` | SYSTEM_CONFIG_RW_SYSTEM_MODE | `55 03 08 05 00 01` | `55 03 02 00 01` | 1 |  |
| `0806` | SYSTEM_CONFIG_RW_METER_CT_SELECT | `55 03 08 06 00 01` | `55 03 02 00 00` | 0 |  |
| `0807` | SYSTEM_CONFIG_RW_BATTERY_READY | `55 03 08 07 00 01` | `55 03 02 00 00` | 0 |  |
| `0808` | SYSTEM_CONFIG_RW_IP_METHOD | `55 03 08 08 00 01` | `55 03 02 00 00` | 0 |  |
| `0809` | SYSTEM_CONFIG_RW_LOCAL_IP_1 | `55 03 08 09 00 02` | `55 03 04 c0 a8 01 01` | 0 xC | network settings - leave alone |
| `080B` | SYSTEM_CONFIG_RW_SUBNET_MASK_1 | `55 03 08 0b 00 02` | `55 03 04 ff ff ff 00` | 0 xFFFFFF | network settings - leave alone |
| `080D` | SYSTEM_CONFIG_RW_GATEWAY_1 | `55 03 08 0d 00 02` | `55 03 04 c0 a8 01 01` | 0 xC | network settings - leave alone |
| `080F` | SYSTEM_CONFIG_RW_MODBUS_ADDRESS | `55 03 08 0f 00 01` | `55 03 02 00 55` | 85 | Modbus address 85 (0x55) - never write |
| `0810` | SYSTEM_CONFIG_RW_MODBUS_BAUD_RATE | `55 03 08 10 00 01` | `55 03 02 00 00` | 0 | baud rate - never write |
| `084F` | TIMING_RW_TIME_PERIOD_CONTROL_FLAG | `55 03 08 4f 00 01` | `55 03 02 00 01` | 1 |  |
| `0850` | TIMING_RW_UPS_RESERVE_SOC | `55 03 08 50 00 01` | `55 03 02 00 0b` | 11 | backup reserve SOC % (cloud: 11%) |
| `0851` | TIMING_RW_TIME_DISCHARGE_START_TIME_1 | `55 03 08 51 00 01` | `55 03 02 00 06` | 6 H | hours; the minutes are in 0x085A (15) - see More findings |
| `0852` | TIMING_RW_TIME_DISCHARGE_STOP_TIME_1 | `55 03 08 52 00 01` | `55 03 02 00 0c` | 12 H |  |
| `0853` | TIMING_RW_TIME_DISCHARGE_START_TIME_2 | `55 03 08 53 00 01` | `55 03 02 00 00` | 0 H |  |
| `0854` | TIMING_RW_TIME_DISCHARGE_STOP_TIME_2 | `55 03 08 54 00 01` | `55 03 02 00 00` | 0 H |  |
| `0855` | TIMING_RW_CHARGE_CUT_SOC | `55 03 08 55 00 01` | `55 03 02 00 64` | 100 |  |
| `0856` | TIMING_RW_TIME_CHARGE_START_TIME_1 | `55 03 08 56 00 01` | `55 03 02 00 00` | 0 H | hours; the minutes are in 0x085E (30) |
| `0857` | TIMING_RW_TIME_CHARGE_STOP_TIME_1 | `55 03 08 57 00 01` | `55 03 02 00 07` | 7 H | hours; the minutes are in 0x085F (30) |
| `0858` | TIMING_RW_TIME_CHARGE_START_TIME_2 | `55 03 08 58 00 01` | `55 03 02 00 00` | 0 H |  |
| `0859` | TIMING_RW_TIME_CHARGE_STOP_TIME_2 | `55 03 08 59 00 01` | `55 03 02 00 00` | 0 H |  |
| `0880` | DISPATCH_RW_DISPATCH_START | `55 03 08 80 00 01` | `55 03 02 00 00` | 0 |  |
| `0881` | DISPATCH_RW_ACTIVE_POWER_1 | `55 03 08 81 00 02` | `55 03 04 00 00 7d 00` | 32000 W | 32000 = 0W idle (int32: 0x0881 high, 0x0882 low) |
| `0883` | DISPATCH_RW_REACTIVE_POWER_1 | `55 03 08 83 00 02` | `55 03 04 00 00 7d 00` | 32000 Var | 32000 = none - inverter resets it to 32000 |
| `0885` | DISPATCH_RW_DISPATCH_MODE | `55 03 08 85 00 01` | `55 03 02 00 00` | 0 |  |
| `0886` | DISPATCH_RW_DISPATCH_SOC | `55 03 08 86 00 01` | `55 03 02 00 00` | 0 % |  |
| `0887` | DISPATCH_RW_DISPATCH_TIME_1 | `55 03 08 87 00 02` | `55 03 04 00 00 00 00` | 0 S |  |
| `08B0` | AUXILIARY_W_EMS_DO0 | `55 03 08 b0 00 01` | `55 03 02 00 00` | 0 |  |
| `08B1` | AUXILIARY_W_EMS_DO1 | `55 03 08 b1 00 01` | `55 03 02 00 00` | 0 |  |
| `08C0` | AUXILIARY_R_EMS_DI0 | `55 03 08 c0 00 01` | `55 03 02 00 00` | 0 |  |
| `08C1` | AUXILIARY_R_EMS_DI1 | `55 03 08 c1 00 01` | `55 03 02 00 00` | 0 |  |
| `08D0` | SYSTEM_OP_R_PV_INVERTER_ENERGY_1 | `55 03 08 d0 00 02` | `55 03 04 00 00 00 00` | 0 kWh |  |
| `08D2` | SYSTEM_OP_R_SYSTEM_TOTAL_PV_ENERGY_1 | `55 03 08 d2 00 02` | `55 03 04 00 24 37 d6` | 237359 kWh | 0.1kWh/bit = 23735.9kWh, matches 0x0092 |
| `08D4` | SYSTEM_OP_R_SYSTEM_FAULT_1 | `55 03 08 d4 00 02` | `55 03 04 00 00 00 00` | 0 |  |
| `1000` | SAFETY_TEST_RW_GRID_REGULATION | `55 03 10 00 00 01` | `55 03 02 00 10` | 16 | 16 = G99 - GRID CODE, never write |
| `FFFE` | CUSTOM_LOAD | `55 03 ff fe 00 02` | `55 83 0b` | exception 0x0b | Alpha2MQTT virtual register: gateway returns 0x0B (inverter gave no answer) |
| `FFFD` | CUSTOM_GRID_CURRENT_A_PHASE | `55 03 ff fd 00 01` | `55 83 0b` | exception 0x0b | as 0xFFFE |
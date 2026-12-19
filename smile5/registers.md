# SMILE 5 register dump

Every holding register 0x0000-0xFFFF was read (function 03, read-only) through AlphaRTU2TCP: **4,368 answered**, 61,168 didn't.  This table has every register in AlphaESS's list, and every other register that isn't zero.  Multi-register values (32-bit numbers, text, the clock) are one row covering their range.  The raw value of every register that answered is in `registers.csv`.

| Address | Raw | Value | Description |
|---|---|---|---|
| `0000` | `0001` | 1 | Grid meter: grid meter ct enable (read/write) |
| `0001` | `0078` | 120 | Grid meter: grid meter ct rate (read/write) |
| `0010`-`0011` | `0000 0000` | 0 kWh | Grid meter: total energy feed to grid |
| `0012`-`0013` | `0000 0000` | 0 kWh | Grid meter: total energy consumed from grid |
| `0014` | `0000` | 0 V | Grid meter: voltage of a phase *(scaled as on a SMILE-B3)* |
| `0015` | `0000` | 0 V | Grid meter: voltage of b phase *(scaled as on a SMILE-B3)* |
| `0016` | `0000` | 0 V | Grid meter: voltage of c phase *(scaled as on a SMILE-B3)* |
| `0017` | `0000` | 0 A | Grid meter: current of a phase |
| `0018` | `0000` | 0 A | Grid meter: current of b phase |
| `0019` | `0000` | 0 A | Grid meter: current of c phase |
| `001A` | `0000` | 0 Hz | Grid meter: frequency |
| `001B`-`001C` | `0000 0000` | 0 W | Grid meter: active power of a phase |
| `001D`-`001E` | `0000 0000` | 0 W | Grid meter: active power of b phase |
| `001F`-`0020` | `0000 0000` | 0 W | Grid meter: active power of c phase |
| `0021`-`0022` | `0000 0000` | 0 W | Grid meter: total active power |
| `0023`-`0024` | `0000 0000` | 0 var | Grid meter: reactive power of a phase |
| `0025`-`0026` | `0000 0000` | 0 var | Grid meter: reactive power of b phase |
| `0027`-`0028` | `0000 0000` | 0 var | Grid meter: reactive power of c phase |
| `0029`-`002A` | `0000 0000` | 0 var | Grid meter: total reactive power |
| `002B`-`002C` | `0000 0000` | 0 VA | Grid meter: apparent power of a phase |
| `002D`-`002E` | `0000 0000` | 0 VA | Grid meter: apparent power of b phase |
| `002F`-`0030` | `0000 0000` | 0 VA | Grid meter: apparent power of c phase |
| `0031`-`0032` | `0000 0000` | 0 VA | Grid meter: total apparent power |
| `0033` | `0000` | 0 | Grid meter: power factor of a phase |
| `0034` | `0000` | 0 | Grid meter: power factor of b phase |
| `0035` | `0000` | 0 | Grid meter: power factor of c phase |
| `0036` | `0000` | 0 | Grid meter: total power factor |
| `0080` | `0000` | 0 | Pv meter: pv meter ct enable (read/write) |
| `0081` | `0001` | 1 | Pv meter: pv meter ct rate (read/write) |
| `0090`-`0091` | `0000 0000` | 0 kWh | Pv meter: total energy feed to grid |
| `0092`-`0093` | `0000 0000` | 0 kWh | Pv meter: total energy consumed from grid |
| `0094` | `0000` | 0 V | Pv meter: voltage of a phase |
| `0095` | `0000` | 0 V | Pv meter: voltage of b phase |
| `0096` | `0000` | 0 V | Pv meter: voltage of c phase |
| `0097` | `0000` | 0 A | Pv meter: current of a phase |
| `0098` | `0000` | 0 A | Pv meter: current of b phase |
| `0099` | `0000` | 0 A | Pv meter: current of c phase |
| `009A` | `0000` | 0 Hz | Pv meter: frequency |
| `009B`-`009C` | `0000 0000` | 0 W | Pv meter: active power of a phase |
| `009D`-`009E` | `0000 0000` | 0 W | Pv meter: active power of b phase |
| `009F`-`00A0` | `0000 0000` | 0 W | Pv meter: active power of c phase |
| `00A1`-`00A2` | `0000 0000` | 0 W | Pv meter: total active power |
| `00A3`-`00A4` | `0000 0000` | 0 var | Pv meter: reactive power of a phase |
| `00A5`-`00A6` | `0000 0000` | 0 var | Pv meter: reactive power of b phase |
| `00A7`-`00A8` | `0000 0000` | 0 var | Pv meter: reactive power of c phase |
| `00A9`-`00AA` | `0000 0000` | 0 var | Pv meter: total reactive power |
| `00AB`-`00AC` | `0000 0000` | 0 VA | Pv meter: apparent power of a phase |
| `00AD`-`00AE` | `0000 0000` | 0 VA | Pv meter: apparent power of b phase |
| `00AF`-`00B0` | `0000 0000` | 0 VA | Pv meter: apparent power of c phase |
| `00B1`-`00B2` | `0000 0000` | 0 VA | Pv meter: total apparent power |
| `00B3` | `0000` | 0 | Pv meter: power factor of a phase |
| `00B4` | `0000` | 0 | Pv meter: power factor of b phase |
| `00B5` | `0000` | 0 | Pv meter: power factor of c phase |
| `00B6` | `0000` | 0 | Pv meter: total power factor |
| `0100` | `0000` | 0 V | Battery home: voltage |
| `0101` | `0000` | 0 A | Battery home: current |
| `0102` | `0000` | 0 | Battery home: soc |
| `0103` | `0000` | No chg, no dischg | Battery home: status |
| `0104` | `0000` | Both relays open | Battery home: relay status |
| `0105` | `0000` | 0 | Battery home: pack id of min cell voltage |
| `0106` | `0000` | 0 | Battery home: cell id of min cell voltage |
| `0107` | `0000` | 0 V | Battery home: min cell voltage *(scaled as on a SMILE-B3)* |
| `0108` | `0000` | 0 | Battery home: pack id of max cell voltage |
| `0109` | `0000` | 0 | Battery home: cell id of max cell voltage |
| `010A` | `0000` | 0 V | Battery home: max cell voltage *(scaled as on a SMILE-B3)* |
| `010B` | `0000` | 0 | Battery home: pack id of min cell temperature |
| `010C` | `0000` | 0 | Battery home: cell id of min cell temperature |
| `010D` | `0000` | 0 °C | Battery home: min cell temperature *(scaled as on a SMILE-B3)* |
| `010E` | `0000` | 0 | Battery home: pack id of max cell temperature |
| `010F` | `0000` | 0 | Battery home: cell id of max cell temperature |
| `0110` | `0000` | 0 °C | Battery home: max cell temperature *(scaled as on a SMILE-B3)* |
| `0111` | `0000` | 0 A | Battery home: max charge current |
| `0112` | `0000` | 0 A | Battery home: max discharge current |
| `0113` | `0240` | 57.6 V | Battery home: charge cut off voltage |
| `0114` | `01E0` | 48 V | Battery home: discharge cut off voltage |
| `0115` | `0000` | 0 | Battery home: bmu software version |
| `0116` | `0000` | 0 | Battery home: lmu software version |
| `0117` | `0000` | 0 | Battery home: iso software version |
| `0118` | `0000` | 0 | Battery home: battery number |
| `0119` | `0000` | 0 kWh | Battery home: battery capacity |
| `011A` | `0018` | M4856-P | Battery home: battery type |
| `011B` | `03E8` | 100 | Battery home: battery soh |
| `011C`-`011D` | `0000 0000` | none | Battery home: battery warning |
| `011E`-`011F` | `0000 0000` | none | Battery home: battery fault |
| `0120`-`0121` | `0000 9517` | 3816.7 kWh | Battery home: battery charge energy |
| `0122`-`0123` | `0000 8FF9` | 3685.7 kWh | Battery home: battery discharge energy |
| `0124`-`0125` | `0000 0078` | 12 kWh | Battery home: battery energy charge from grid |
| `0126` | `0000` | 0 W | Battery home: battery power |
| `0127` | `0000` | 0 min | Battery home: battery remaining time |
| `0128` | `0000` | 0 | Battery home: battery implementation charge soc |
| `0129` | `0000` | 0 | Battery home: battery implementation discharge soc |
| `012A` | `0000` | 0 | Battery home: battery remaining charge soc |
| `012B` | `0000` | 0 | Battery home: battery remaining discharge soc |
| `012C` | `0000` | 0 W | Battery home: battery max charge power |
| `012D` | `0000` | 0 W | Battery home: battery max discharge power |
| `012E` | `0000` | Open | Battery home: battery mos control (read/write) |
| `012F` | `0000` | Disable | Battery home: battery soc calibration |
| `0130` | `0000` | 0 | Battery home: battery single cut error code |
| `0131`-`0132` | `0000 0000` | 0 | Battery home: battery fault 1 |
| `0133`-`0134` | `0000 0000` | 0 | Battery home: battery fault 2 |
| `0135`-`0136` | `0000 0000` | 0 | Battery home: battery fault 3 |
| `0137`-`0138` | `0000 0000` | 0 | Battery home: battery fault 4 |
| `0139`-`013A` | `0000 0000` | 0 | Battery home: battery fault 5 |
| `013B`-`013C` | `0000 0000` | 0 | Battery home: battery fault 6 |
| `013D`-`013E` | `0000 0000` | none | Battery home: battery warning 1 |
| `013F`-`0140` | `0000 0000` | none | Battery home: battery warning 2 |
| `0141`-`0142` | `0000 0000` | none | Battery home: battery warning 3 |
| `0143`-`0144` | `0000 0000` | none | Battery home: battery warning 4 |
| `0145`-`0146` | `0000 0000` | none | Battery home: battery warning 5 |
| `0147`-`0148` | `0000 0000` | none | Battery home: battery warning 6 |
| `0400` | `094C` | 238 V | Inverter home: voltage l1 |
| `0401` | `0000` | 0 V | Inverter home: voltage l2 |
| `0402` | `0000` | 0 V | Inverter home: voltage l3 |
| `0403` | `0001` | 0.1 A | Inverter home: current l1 |
| `0404` | `0000` | 0 A | Inverter home: current l2 |
| `0405` | `0000` | 0 A | Inverter home: current l3 |
| `0406`-`0407` | `0000 0000` | 0 W | Inverter home: power l1 *(scaled as on a SMILE-B3)* |
| `0408`-`0409` | `0000 0000` | 0 W | Inverter home: power l2 |
| `040A`-`040B` | `0000 0000` | 0 W | Inverter home: power l3 |
| `040C`-`040D` | `0000 0000` | 0 W | Inverter home: power total *(scaled as on a SMILE-B3)* |
| `040E` | `0000` | 0 V | Inverter home: backup voltage l1 |
| `040F` | `0000` | 0 V | Inverter home: backup voltage l2 |
| `0410` | `0000` | 0 V | Inverter home: backup voltage l3 |
| `0411` | `0000` | 0 A | Inverter home: backup current l1 |
| `0412` | `0000` | 0 A | Inverter home: backup current l2 |
| `0413` | `0000` | 0 A | Inverter home: backup current l3 |
| `0414`-`0415` | `0000 0000` | 0 W | Inverter home: backup power l1 |
| `0416`-`0417` | `0000 0000` | 0 W | Inverter home: backup power l2 |
| `0418`-`0419` | `0000 0000` | 0 W | Inverter home: backup power l3 |
| `041A`-`041B` | `0000 0000` | 0 W | Inverter home: backup power total |
| `041C` | `1384` | 49.96 Hz | Inverter home: frequency *(scaled as on a SMILE-B3)* |
| `041D` | `0000` | 0 V | Inverter home: pv1 voltage |
| `041E` | `0000` | 0 A | Inverter home: pv1 current |
| `041F`-`0420` | `0000 0000` | 0 W | Inverter home: pv1 power |
| `0421` | `0000` | 0 V | Inverter home: pv2 voltage |
| `0422` | `0000` | 0 A | Inverter home: pv2 current |
| `0423`-`0424` | `0000 0000` | 0 W | Inverter home: pv2 power |
| `0425` | `0000` | 0 V | Inverter home: pv3 voltage |
| `0426` | `0000` | 0 A | Inverter home: pv3 current |
| `0427`-`0428` | `0000 0000` | 0 W | Inverter home: pv3 power |
| `0429` | `0000` | 0 V | Inverter home: pv4 voltage |
| `042A` | `0000` | 0 A | Inverter home: pv4 current |
| `042B`-`042C` | `0000 0000` | 0 W | Inverter home: pv4 power |
| `042D` | `0000` | 0 V | Inverter home: pv5 voltage |
| `042E` | `0000` | 0 A | Inverter home: pv5 current |
| `042F`-`0430` | `0000 0000` | 0 W | Inverter home: pv5 power |
| `0431` | `0000` | 0 V | Inverter home: pv6 voltage |
| `0432` | `0000` | 0 A | Inverter home: pv6 current |
| `0433`-`0434` | `0000 0000` | 0 W | Inverter home: pv6 power |
| `0435` | `00F0` | 24.0 °C (0.1°C/bit as listed - checked: unit in an 18-20°C room; a SMILE-B3 uses 0.01) | Inverter home: inverter temp |
| `0436`-`0437` | `0000 0000` | none | Inverter home: inverter warning 1 |
| `0438`-`0439` | `0000 0000` | none | Inverter home: inverter warning 2 |
| `043A`-`043B` | `0000 0000` | none | Inverter home: inverter fault 1 |
| `043C`-`043D` | `0000 0000` | none | Inverter home: inverter fault 2 |
| `043E`-`043F` | `0001 7EC5` | 9798.9 kWh | Inverter home: inverter total pv energy |
| `0440` | `0000` | Waiting | Inverter home: working mode |
| `0640`-`0644` | `0000 0000 0000 0000 0000` | "" | Inverter info: master software version |
| `0645`-`0649` | `0000 0000 0000 0000 0000` | "" | Inverter info: slave software version |
| `064A`-`0653` | `0000 0000 0000 0000 0000 0000 0000 0000 0000 0000` | "" | Inverter info: serial number |
| `0740`-`0742` | `1A0C 1310 1207` | 2026-12-19 16:18:07 | System info: system time (read/write) |
| `0743`-`074A` | `414C XXXX XXXX XXXX XXXX XXXX XXXX XXXX` | "AL*************" | System info: ems serial number |
| `074B`-`074D` | `0001 0002 0044` | V1.02.68 | System info: ems version |
| `074E` | `0000` | 0 | System info: protocol version |
| `0800` | `000A` | 10 % | System config: max feed into grid percent (read/write) |
| `0801`-`0802` | `0000 21FC` | 8700 W | System config: pv capacity storage (read/write) |
| `0803`-`0804` | `0000 12C0` | 4800 W | System config: pv capacity of grid inverter (read/write) |
| `0805` | `0002` | DC mode | System config: system mode (read/write) |
| `0806` | `0003` | Grid & PV use meter | System config: meter ct select (read/write) |
| `0807` | `0000` | Off | System config: battery ready (read/write) |
| `0808` | `0000` | DHCP | System config: ip method (read/write) |
| `0809`-`080A` | `C0A8 3202` | 192.168.50.2 | System config: local ip (read/write) |
| `080B`-`080C` | `FFFF FF00` | 255.255.255.0 | System config: subnet mask (read/write) |
| `080D`-`080E` | `C0A8 3201` | 192.168.50.1 | System config: gateway (read/write) |
| `080F` | `0055` | 85 | System config: modbus address (read/write) |
| `0810` | `0000` | 9600 | System config: modbus baud rate (read/write) |
| `084F` | `0000` | Disabled | Timing: time period control flag (read/write) |
| `0850` | `000A` | 10 % | Timing: ups reserve soc (read/write) *(scaled as on a SMILE-B3)* |
| `0851` | `000F` | 15 h | Timing: time discharge start time (read/write) |
| `0852` | `0009` | 9 h | Timing: time discharge stop time (read/write) |
| `0853` | `0000` | 0 h | Timing: time discharge start time 2 (read/write) |
| `0854` | `0000` | 0 h | Timing: time discharge stop time 2 (read/write) |
| `0855` | `0064` | 100 % | Timing: charge cut soc (read/write) *(scaled as on a SMILE-B3)* |
| `0856` | `0008` | 8 h | Timing: time charge start time (read/write) |
| `0857` | `000A` | 10 h | Timing: time charge stop time (read/write) |
| `0858` | `0000` | 0 h | Timing: time charge start time 2 (read/write) |
| `0859` | `0000` | 0 h | Timing: time charge stop time 2 (read/write) |
| `085A` | `0000` | 0 min | Timing: discharge period 1 start minute (read/write) |
| `085B` | `0000` | 0 min | Timing: discharge period 1 stop minute (read/write) |
| `085C` | `0000` | 0 min | Timing: discharge period 2 start minute (read/write) |
| `085D` | `0000` | 0 min | Timing: discharge period 2 stop minute (read/write) |
| `085E` | `0000` | 0 min | Timing: charge period 1 start minute (read/write) |
| `085F` | `0000` | 0 min | Timing: charge period 1 stop minute (read/write) |
| `0860` | `0000` | 0 min | Timing: charge period 2 start minute (read/write) |
| `0861` | `0000` | 0 min | Timing: charge period 2 stop minute (read/write) |
| `0880` | `0000` | Stop | Dispatch: dispatch start (read/write) |
| `0881`-`0882` | `0000 7D00` | +0 W (none) | Dispatch: active power (read/write) |
| `0883`-`0884` | `0000 7D00` | +0 var (none) | Dispatch: reactive power (read/write) |
| `0885` | `0000` | 0 (not set) | Dispatch: dispatch mode (read/write) |
| `0886` | `0000` | 0.0% | Dispatch: dispatch soc (read/write) |
| `0887`-`0888` | `0000 0000` | 0 s | Dispatch: dispatch time (read/write) |
| `08B0` | `0000` | 0 | Auxiliary: ems do0 (write) |
| `08B1` | `0000` | 0 | Auxiliary: ems do1 (write) |
| `08C0` | `0000` | 0 | Auxiliary: ems di0 |
| `08C1` | `0000` | 0 | Auxiliary: ems di1 |
| `08D0`-`08D1` | `0000 12C0` | 480 kWh | System op: pv inverter energy |
| `08D2`-`08D3` | `0000 0000` | 0 kWh | System op: system total pv energy |
| `08D4`-`08D5` | `0000 0000` | none | System op: system fault |
| `1000` | `000E` | G59_3 UK >16A per phase (old, pre-2019) | Safety test: grid regulation (read/write) |
| `1101`-`1108` | `414C XXXX XXXX XXXX XXXX XXXX XXXX XXXX` | "AL*************" | Not in AlphaESS's list - text |
| `1109` | `BC97` | 48279 (signed -17257) | Not in AlphaESS's list |
| `110A` | `4000` | 16384 | Not in AlphaESS's list |
| `110B` | `7D8D` | 32141 | Not in AlphaESS's list |
| `110C` | `0006` | 6 | Not in AlphaESS's list |
| `FFFD` | - | no answer | Custom grid current a phase |
| `FFFE`-`FFFF` | - | no answer | Custom load |

## Not in the table

**Answered 0, not in AlphaESS's list** (4,045 registers): 0002-000F, 0037-007F, 0082-008F, 00B7-00FF, 0149-03FF, 0441-063F, 0654-073F, 074F-07FF, 0811-084E, 0862-087F, 0889-08AF, 08B2-08BF, 08C2-08CF, 08D6-0FFF, 1001-1100, 110D-110F

**No answer** (61,168 registers): 1110-FFFF

*The serial number is masked here; the full table is kept out of git.*

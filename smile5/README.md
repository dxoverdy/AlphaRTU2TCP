# SMILE 5 working area

A separate corner of the repo for a bare AlphaESS SMILE 5 (base unit only: no batteries, no Wi-Fi
dongle) - not part of AlphaRTU2TCP's firmware or its documentation.

**2026-12-19:** AlphaRTU2TCP was moved onto the SMILE 5 (USB power, LAN through the bridge, RS485) and
every holding register was dumped through its Modbus TCP gateway.  The SMILE 5 has no native Modbus
TCP on its LAN port (probed by the gateway: no answer on 502).

| File | What it is |
|---|---|
| `registers.md` | The dump as a table: address → raw → value → description (serial number masked) |
| `registers.csv` | The raw value of every register that answered (serial number masked) |
| `gitexcluded/` | **Not in git**: the dump itself (`dump.json`) and the unmasked table and CSV |
| `mb.py` | A tiny Modbus TCP client - **function 03 only, it cannot write** |
| `dump.py` | Reads 0x0000-0xFFFF through the gateway: blocks of 125, then 16, then the exact edges of each area |
| `make_table.py` | Builds the table, using Alpha2MQTT's `src/Definitions.h` (AlphaESS V1.23) for names and scaling, plus the SMILE-B3's findings (`docs/smile-b3-survey.md`) |
| `alphatext_cli.cpp` | The firmware's own lookup texts (`src/AlphaText.cpp`) on the command line, for the table |

To repeat it:

    clang++ -std=c++17 -I../src -o alphatext_cli alphatext_cli.cpp ../src/AlphaText.cpp
    python3 dump.py 192.168.1.145      # about 25 minutes; resumes if stopped
    python3 make_table.py ../../Alpha2MQTT/src/Definitions.h

**Before moving AlphaRTU2TCP off your own inverter**, stop Home Assistant's Modbus polling
(service `modbus.stop`, hub `alphartu2tcp`): another inverter's totals look like meter resets and
poison the energy statistics.  AlphaRTU2TCP also sets the clock of whatever inverter it's attached to.

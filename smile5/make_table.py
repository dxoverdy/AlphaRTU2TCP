#!/usr/bin/env python3
"""make_table.py - turn gitexcluded/dump.json into registers.md (address -> raw -> meaning -> description)
and registers.csv (every register that answered, raw).

The full versions go to gitexcluded/ (kept out of git); the copies next to this script have the
serial number masked wherever it appears (the EMS serial at 0x0743-0x074A, and any other register run
holding the same text), keeping only its "AL" prefix.

    python3 make_table.py [path to Alpha2MQTT's src/Definitions.h]

Descriptions and scaling come from Alpha2MQTT's register list (AlphaESS V1.23), plus registers
found later on the SMILE-B3 (docs/smile-b3-survey.md).  Lookup texts come from the firmware's own
src/AlphaText.cpp through alphatext_cli (built from alphatext_cli.cpp).
"""
import json, re, subprocess, sys
from pathlib import Path

HERE = Path(__file__).parent
DEFS = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent.parent / "Alpha2MQTT" / "src" / "Definitions.h"
regs = {int(k, 16): v for k, v in json.loads((HERE / "gitexcluded" / "dump.json").read_text()).items()}

line_re = re.compile(r'^#define\s+REG_(\w+)\s+(0x[0-9A-Fa-f]+)\s*//\s*(.*?)\s*//\s*(\d+)\s*Bytes?\s*//\s*(.*)$')
entries = {}
for line in DEFS.read_text(errors="replace").splitlines():
    m = line_re.match(line.strip().replace("\t", " "))
    if m:
        name, addr, note, size, typ = m.groups()
        a = int(addr, 16)
        if a == 0xFFFF:
            continue
        entries[a] = dict(name=re.sub(r"_1$", "", name), note=" ".join(note.split()),
                          count=max(1, int(size) // 2), type=" ".join(typ.split()).split("**")[0].strip())

# Found after the V1.23 list, on the SMILE-B3
for a, what in ((0x085A, "discharge period 1 start minute"), (0x085B, "discharge period 1 stop minute"),
                (0x085C, "discharge period 2 start minute"), (0x085D, "discharge period 2 stop minute"),
                (0x085E, "charge period 1 start minute"), (0x085F, "charge period 1 stop minute"),
                (0x0860, "charge period 2 start minute"), (0x0861, "charge period 2 stop minute")):
    entries[a] = dict(name="TIMING_RW_" + what.upper().replace(" ", "_"), note="1 minute/bit", count=1, type="Unsigned Short")
entries[0x0740] = dict(name="SYSTEM_INFO_RW_SYSTEM_TIME", note="CLOCK", count=3, type="Unsigned Short")
entries.pop(0x0741, None); entries.pop(0x0742, None)
entries[0x0743] = dict(name="SYSTEM_INFO_R_EMS_SERIAL_NUMBER", note="ASCII", count=8, type="Unsigned Char")
entries[0x074B] = dict(name="SYSTEM_INFO_R_EMS_VERSION", note="EMSVERSION", count=3, type="Unsigned Short")
entries.pop(0x074C, None); entries.pop(0x074D, None)

# Where a SMILE-B3 disagreed with the list (docs/smile-b3-survey.md)
B3_SCALE = {0x0014: (0.1, "V"), 0x0015: (0.1, "V"), 0x0016: (0.1, "V"), 0x041C: (0.01, "Hz"),
            0x0107: (0.01, "V"), 0x010A: (0.01, "V"), 0x010D: (0.1, "°C"), 0x0110: (0.1, "°C"),
            0x0850: (1, "%"), 0x0855: (1, "%")}
INT16_LOW = {0x0406, 0x040C}      # a signed 16-bit value in the low register; the high one is always 0

LOOKUPS = {
    "BATTERY MOS CONTROL": {0: "Open", 1: "Close"},
    "BATTERY SOC CALIBRATION": {0: "Disable", 1: "Enable"},
    "SYSTEM MODE": {1: "AC mode", 2: "DC mode", 3: "Hybrid mode"},
    "METER CT SELECT": {0: "Grid & PV use CT", 1: "Grid CT, PV meter", 2: "Grid meter, PV CT", 3: "Grid & PV use meter"},
    "BATTERY READY": {0: "Off", 1: "On"},
    "IP METHOD": {0: "DHCP", 1: "Static"},
    "MODBUS BAUD RATE": {0: "9600", 1: "115200", 2: "256000", 3: "19200"},
    "TIME PERIOD CONTROL FLAG": {0: "Disabled", 1: "Charge periods on", 2: "Discharge periods on", 3: "Charge and discharge periods on"},
    "DISPATCH START": {0: "Stop", 1: "Start"},
}
CLI_KIND = {"Note1": "battstatus", "Note2": "battrelay", "Note3": "batttype", "Note4": "battfault",
            "Note5": "workmode", "Note6": "sysfault", "Note7": "dispatch", "GRID REGULATION": "grid"}


def cli(kind, *vals):
    return subprocess.run([str(HERE / "alphatext_cli"), kind, *map(str, vals)], capture_output=True, text=True).stdout.strip()


def ascii_of(words):
    b = b"".join(w.to_bytes(2, "big") for w in words)
    return b.replace(b"\0", b"").decode("ascii", "replace").strip()


def printable(words, minimum=4):
    b = b"".join(w.to_bytes(2, "big") for w in words)
    return len(b) >= minimum and all(32 <= c < 127 for c in b)


def describe(name):
    m = re.match(r"(.*?)_(RW|R|W)_(.*)", name)
    if not m:
        return name.replace("_", " ").capitalize()
    section, rw, rest = m.groups()
    access = {"R": "", "RW": " (read/write)", "W": " (write)"}[rw]
    return f"{section.replace('_', ' ').capitalize()}: {rest.replace('_', ' ').lower()}{access}"


def meaning(a, e, words):
    note, typ, n = e["note"], e["type"], e["count"]
    if "Char" in typ or "ASCII" in note:
        return f'"{ascii_of(words)}"'
    if note == "EMSVERSION":
        return f"V{words[0]}.{words[1]:02d}.{words[2]}"
    if a == 0x0740:
        b = [x for w in words for x in (w >> 8, w & 0xFF)]
        return f"20{b[0]:02d}-{b[1]:02d}-{b[2]:02d} {b[3]:02d}:{b[4]:02d}:{b[5]:02d}"
    if "192.168" in note or "255.255" in note:
        v = words[0] << 16 | words[1]
        return ".".join(str(v >> s & 0xFF) for s in (24, 16, 8, 0))
    if "DISPATCH_MODE" in e["name"] and words[0] == 0:
        return "0 (not set)"
    for key, kind in CLI_KIND.items():
        if key in note:
            if kind == "invwarn" or kind == "invfault":
                pass
            return cli(kind, *([words[0] << 16 | words[1]] if n == 2 else [words[0]]))
    if "WARNING" in e["name"] and "INVERTER_HOME" in e["name"]:
        return cli("invwarn", words[0] << 16 | words[1])
    if "FAULT" in e["name"] and "INVERTER_HOME" in e["name"]:
        return cli("invfault", words[0] << 16 | words[1])
    if "BATTERY_WARNING" in e["name"]:
        return cli("battwarn", words[0] << 16 | words[1])
    for key, table in LOOKUPS.items():
        if key in note:
            return table.get(words[0], f"unknown ({words[0]})")
    # numbers
    v = words[0] << 16 | words[1] if n == 2 else words[0]
    if a in INT16_LOW:
        v = words[1] - 65536 if words[1] >= 32768 else words[1]
    elif typ in ("Short",) and v >= 32768:
        v -= 65536
    elif typ in ("Integer", "Int") and v >= 1 << 31:
        v -= 1 << 32
    if "Offset: 32000" in note:
        v -= 32000
        return f"{v:+d} {'var' if 'Var' in note else 'W'} ({'discharge' if v > 0 else 'charge' if v < 0 else 'none'})"
    if "0.4%" in note:
        return f"{v * 0.4:.1f}%"
    if a == 0x0435:
        return f"{v * 0.1:.1f} °C (0.1°C/bit as listed - checked: unit in an 18-20°C room; a SMILE-B3 uses 0.01)"
    if "DISPATCH_MODE" in e["name"] and v == 0:
        return "0 (not set)"
    scale, unit = B3_SCALE.get(a, (None, None))
    if scale is None:
        m = re.match(r"^([0-9]*\.?[0-9]+)\s*([A-Za-z%°]*)", note)
        scale, unit = (float(m.group(1)), m.group(2)) if m else (1, "")
        unit = {"D": "°C", "H": "h", "S": "s", "var": "var", "VA": "VA"}.get(unit, unit)
        unit = re.sub(r"/bit$", "", unit)
    if "_ID_OF_" in e["name"]:
        unit = ""
    if note.startswith("1 minute"):
        unit = "min"
    val = v * scale
    txt = (f"{val:.3f}".rstrip("0").rstrip(".") if scale < 1 else f"{int(val)}") + (f" {unit}" if unit else "")
    return txt


def raw(words):
    return " ".join(f"{w:04X}" for w in words)


rows, used = [], set()
for a in sorted(entries):
    e = entries[a]
    span = range(a, a + e["count"])
    if not all(x in regs for x in span):
        rows.append((a, f"`{a:04X}`" + (f"-`{a + e['count'] - 1:04X}`" if e["count"] > 1 else ""), "-", "no answer", describe(e["name"])))
        continue
    words = [regs[x] for x in span]
    used.update(span)
    addr = f"`{a:04X}`" + (f"-`{a + e['count'] - 1:04X}`" if e["count"] > 1 else "")
    note = ""
    if a in B3_SCALE or a in INT16_LOW:
        note = " *(scaled as on a SMILE-B3)*"
    rows.append((a, addr, f"`{raw(words)}`", meaning(a, e, words), describe(e["name"]) + note))

# Undocumented registers that aren't zero: text runs as one row, others one row each
undoc = [a for a in sorted(regs) if a not in used and regs[a] != 0]
i = 0
while i < len(undoc):
    a = undoc[i]
    j = i
    while j + 1 < len(undoc) and undoc[j + 1] == undoc[j] + 1:
        j += 1
    run = undoc[i:j + 1]
    k = 0
    while k < len(run):
        # The longest run of text starting here (at least 3 registers), else one register
        e = k
        while e < len(run) and printable([regs[run[e]]], 1):
            e += 1
        if e < len(run) and regs[run[e]] & 0xFF == 0 and 32 <= regs[run[e]] >> 8 < 127:
            e += 1			# a last character followed by the terminating zero
        if e - k >= 3:
            words = [regs[x] for x in run[k:e]]
            rows.append((run[k], f"`{run[k]:04X}`-`{run[e - 1]:04X}`", f"`{raw(words)}`", f'"{ascii_of(words)}"', "Not in AlphaESS's list - text"))
            k = e
            continue
        x, w = run[k], regs[run[k]]
        sw = w - 65536 if w >= 32768 else w
        rows.append((x, f"`{x:04X}`", f"`{w:04X}`", f"{w}" + (f" (signed {sw})" if sw != w else ""), "Not in AlphaESS's list"))
        k += 1
    i = j + 1
rows.sort()


def ranges(addrs):
    out, addrs = [], sorted(addrs)
    i = 0
    while i < len(addrs):
        j = i
        while j + 1 < len(addrs) and addrs[j + 1] == addrs[j] + 1:
            j += 1
        out.append(f"{addrs[i]:04X}-{addrs[j]:04X}" if j > i else f"{addrs[i]:04X}")
        i = j + 1
    return out


zero = [a for a in regs if a not in used and regs[a] == 0]
silent = [a for a in range(0x10000) if a not in regs]
md = ["# SMILE 5 register dump", "",
      f"Every holding register 0x0000-0xFFFF was read (function 03, read-only) through AlphaRTU2TCP: "
      f"**{len(regs):,} answered**, {len(silent):,} didn't.  This table has every register in AlphaESS's list, "
      f"and every other register that isn't zero.  Multi-register values (32-bit numbers, text, the clock) "
      f"are one row covering their range.  The raw value of every register that answered is in `registers.csv`.", "",
      "| Address | Raw | Value | Description |", "|---|---|---|---|"]
md += [f"| {r[1]} | {r[2]} | {r[3]} | {r[4]} |" for r in rows]
md += ["", "## Not in the table", "",
       f"**Answered 0, not in AlphaESS's list** ({len(zero):,} registers): " + ", ".join(ranges(zero)), "",
       f"**No answer** ({len(silent):,} registers): " + ", ".join(ranges(silent)), ""]
md_text = "\n".join(md)
csv_text = "address,raw_hex,raw_decimal\n" + "".join(f"0x{a:04X},{regs[a]:04X},{regs[a]}\n" for a in sorted(regs))
(HERE / "gitexcluded" / "registers.md").write_text(md_text)
(HERE / "gitexcluded" / "registers.csv").write_text(csv_text)

# Redacted copies for git: every run of registers holding the serial number, after its "AL"
serial_words = [regs.get(a, 0) for a in range(0x0743, 0x074B)]
serial = ascii_of(serial_words)
hidden = set()
if len(serial) > 2:
    for a in sorted(regs):
        if [regs.get(a + i) for i in range(len(serial_words))] == serial_words:
            hidden.update(range(a + 1, a + len(serial_words)))
    md_text = md_text.replace(serial, serial[:2] + "*" * (len(serial) - 2))
    md_text = md_text.replace(raw(serial_words), raw(serial_words[:1]) + " XXXX" * (len(serial_words) - 1))
    for a in hidden:
        md_text = md_text.replace(f"| `{a:04X}` | `{regs[a]:04X}` |", f"| `{a:04X}` | `XXXX` |")
csv_red = "address,raw_hex,raw_decimal\n" + "".join(
    f"0x{a:04X},XXXX,redacted\n" if a in hidden else f"0x{a:04X},{regs[a]:04X},{regs[a]}\n" for a in sorted(regs))
(HERE / "registers.md").write_text(md_text + "\n*The serial number is masked here; the full table is kept out of git.*\n")
(HERE / "registers.csv").write_text(csv_red)
assert serial[2:] not in (HERE / "registers.md").read_text() and serial[2:] not in csv_red
print(f"serial masked in {len(hidden)} registers")
print(f"{len(rows)} rows, {len(regs)} registers answered, {len(undoc)} undocumented non-zero")

#!/usr/bin/env python3
"""
make_pinouts.py - draws the wiring diagrams in this folder from the pin lists below.

    python3 docs/make_pinouts.py

Writes pinout-30pin.svg, pinout-38pin.svg, w5500.svg and power.svg next to this script.
If you change include/pins.h, change the lists here to match and run it again.
Plain SVG on a white background, so it reads the same in GitHub's light and dark themes.
"""
from pathlib import Path

OUT = Path(__file__).resolve().parent
FONT = "Helvetica, Arial, sans-serif"
COL = {"eth": "#0057d9", "rs": "#d14900", "oled": "#b0127a", "nav": "#00806a",
       "pwr": "#e4002b", "gnd": "#111111", "no": "#8a8a8a"}
MUTE = "#6b6b6b"
BOARD = "#1d3557"
SHIELD = "#c9ccd1"

# Each pin: (board label, GPIO number or "", colour key, where it goes, note)
# Top to bottom, as seen from above with the USB socket at the bottom.
DEVKIT_30_LEFT = [
    ("EN", "", "no", "Don't connect", "reset button"),
    ("VP", "36", "no", "Spare", "input only"),
    ("VN", "39", "no", "Spare", "input only"),
    ("D34", "34", "no", "Spare", "input only"),
    ("D35", "35", "no", "Spare", "input only"),
    ("D32", "32", "nav", "Nav UP", ""),
    ("D33", "33", "rs", "RS485 DE+RE", "only on MAX485 boards"),
    ("D25", "25", "nav", "Nav DWN", ""),
    ("D26", "26", "nav", "Nav LFT", ""),
    ("D27", "27", "nav", "Nav RHT", ""),
    ("D14", "14", "nav", "Nav MID", ""),
    ("D12", "12", "nav", "Nav SET", "switch to COM only"),
    ("D13", "13", "eth", "W5500 RST", ""),
    ("GND", "", "gnd", "Ground", "nav COM, modules"),
    ("VIN", "", "no", "Not used", "no power here"),
]
DEVKIT_30_RIGHT = [
    ("D23", "23", "eth", "W5500 MOSI", ""),
    ("D22", "22", "oled", "OLED SCL", ""),
    ("TX0", "1", "no", "USB serial", "leave"),
    ("RX0", "3", "no", "USB serial", "leave"),
    ("D21", "21", "oled", "OLED SDA", ""),
    ("D19", "19", "eth", "W5500 MISO", ""),
    ("D18", "18", "eth", "W5500 SCLK", ""),
    ("D5", "5", "eth", "W5500 SCS", ""),
    ("TX2", "17", "rs", "RS485 DI / RXD", ""),
    ("RX2", "16", "rs", "RS485 RO / TXD", ""),
    ("D4", "4", "eth", "W5500 INT", ""),
    ("D2", "2", "no", "On-board LED", "leave"),
    ("D15", "15", "nav", "Nav RST (Back)", "switch to COM only"),
    ("GND", "", "gnd", "Ground", "buck OUT-, modules"),
    ("3V3", "", "pwr", "3.3V in from buck", "+ 470µF, feeds modules"),
]

DEVKIT_38_LEFT = [
    ("3V3", "", "pwr", "3.3V in from buck", "+ 470µF, feeds modules"),
    ("EN", "", "no", "Don't connect", "reset button"),
    ("VP", "36", "no", "Spare", "input only"),
    ("VN", "39", "no", "Spare", "input only"),
    ("34", "34", "no", "Spare", "input only"),
    ("35", "35", "no", "Spare", "input only"),
    ("32", "32", "nav", "Nav UP", ""),
    ("33", "33", "rs", "RS485 DE+RE", "only on MAX485 boards"),
    ("25", "25", "nav", "Nav DWN", ""),
    ("26", "26", "nav", "Nav LFT", ""),
    ("27", "27", "nav", "Nav RHT", ""),
    ("14", "14", "nav", "Nav MID", ""),
    ("12", "12", "nav", "Nav SET", "switch to COM only"),
    ("GND", "", "gnd", "Ground", "nav COM, modules"),
    ("13", "13", "eth", "W5500 RST", ""),
    ("SD2", "9", "no", "Flash chip", "never use"),
    ("SD3", "10", "no", "Flash chip", "never use"),
    ("CMD", "11", "no", "Flash chip", "never use"),
    ("5V", "", "no", "Not used", "no power here"),
]
DEVKIT_38_RIGHT = [
    ("GND", "", "gnd", "Ground", "buck OUT-, modules"),
    ("23", "23", "eth", "W5500 MOSI", ""),
    ("22", "22", "oled", "OLED SCL", ""),
    ("TX", "1", "no", "USB serial", "leave"),
    ("RX", "3", "no", "USB serial", "leave"),
    ("21", "21", "oled", "OLED SDA", ""),
    ("GND", "", "gnd", "Ground", ""),
    ("19", "19", "eth", "W5500 MISO", ""),
    ("18", "18", "eth", "W5500 SCLK", ""),
    ("5", "5", "eth", "W5500 SCS", ""),
    ("17", "17", "rs", "RS485 DI / RXD", ""),
    ("16", "16", "rs", "RS485 RO / TXD", ""),
    ("4", "4", "eth", "W5500 INT", ""),
    ("0", "0", "no", "BOOT button", "leave"),
    ("2", "2", "no", "Status LED", "leave (LED if fitted)"),
    ("15", "15", "nav", "Nav RST (Back)", "switch to COM only"),
    ("SD1", "8", "no", "Flash chip", "never use"),
    ("SD0", "7", "no", "Flash chip", "never use"),
    ("CLK", "6", "no", "Flash chip", "never use"),
]

# W5500 10-pin header, as two rows of five: (pin, colour, destination)
W5500 = [
    [("5V", "no", "Leave empty"), ("3.3V", "pwr", "3V3 rail")],
    [("GND", "gnd", "GND"), ("MISO", "eth", "GPIO19")],
    [("RST", "eth", "GPIO13"), ("MOSI", "eth", "GPIO23")],
    [("INT", "eth", "GPIO4"), ("SCS", "eth", "GPIO5")],
    [("NC", "no", "Nothing"), ("SCLK", "eth", "GPIO18")],
]


def esc(t):
    return t.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def svg(w, h, body, label):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}" '
            f'role="img" aria-label="{esc(label)}" font-family="{FONT}">\n'
            f'<rect width="{w}" height="{h}" fill="#ffffff"/>\n{body}</svg>\n')


def text(x, y, t, size=14, fill="#111111", anchor="start", weight="400"):
    return (f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" text-anchor="{anchor}" '
            f'font-weight="{weight}">{esc(t)}</text>\n')


def wire(x1, y1, x2, y2, c):
    dash = ' stroke-dasharray="3 4"' if c == "no" else ""
    width = 1.5 if c == "no" else 3
    return f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{COL[c]}" stroke-width="{width}"{dash}/>\n'


def legend(y):
    items = [("eth", "W5500 Ethernet"), ("rs", "RS485 module"), ("oled", "OLED"),
             ("nav", "Navigation buttons"), ("pwr", "3.3V power"), ("gnd", "Ground"), ("no", "Leave empty")]
    out, x = "", 20
    for c, name in items:
        out += f'<circle cx="{x + 6}" cy="{y - 5}" r="6" fill="{COL[c]}"/>\n' + text(x + 18, y, name, 13)
        x += 30 + len(name) * 7.2
    return out


def board(title, left, right, path):
    n = max(len(left), len(right))
    y0, dy, bx, bw = 210, 34, 430, 240
    last = y0 + (n - 1) * dy
    btm = last + 60
    h = btm + 30
    b = text(20, 34, title, 20, weight="700")
    b += text(20, 58, "Seen from above: components up, aerial at the top, USB at the bottom.", 13, MUTE)
    b += legend(88)
    b += f'<rect x="{bx}" y="110" width="{bw}" height="{btm - 110}" rx="10" fill="{BOARD}"/>\n'
    b += f'<rect x="470" y="122" width="160" height="62" rx="4" fill="{SHIELD}"/>\n'
    b += '<path d="M496 132h18v18h18v-18h18v18h18v-18h18v18h18v-18h4" fill="none" stroke="#3a3f47" stroke-width="3"/>\n'
    b += text(550, 176, "ESP-WROOM-32", 12, "#2a2e35", "middle", "700")
    b += f'<rect x="515" y="{btm - 26}" width="70" height="44" rx="4" fill="{SHIELD}"/>\n'
    b += text(550, btm + 2, "USB", 12, "#2a2e35", "middle", "700")
    for side, pins in ((-1, left), (1, right)):
        L = side < 0
        for i, (silk, gp, c, dev, note) in enumerate(pins):
            y = y0 + i * dy
            px = bx + 16 if L else bx + bw - 16
            wx = 360 if L else 740
            b += wire(px, y, wx, y, c)
            fill = "#ffffff" if c == "no" else COL[c]
            ring = COL[c] if c != "gnd" else "#ffffff"
            b += f'<circle cx="{px}" cy="{y}" r="7" fill="{fill}" stroke="{ring}" stroke-width="2"/>\n'
            b += f'<circle cx="{px}" cy="{y}" r="2.5" fill="{BOARD}"/>\n'
            b += text(px + 14 if L else px - 14, y + 4, silk, 12, "#ffffff", "start" if L else "end", "700")
            if gp:
                b += text(wx + 6 if L else wx - 6, y - 6, f"GPIO{gp}", 10, MUTE, "start" if L else "end")
            dev_t = f'<tspan fill="{COL[c]}" font-weight="700">{esc(dev)}</tspan>'
            note_t = f'<tspan fill="{MUTE}" font-size="12">{esc(note)}</tspan>' if note else ""
            parts = f"{note_t}  {dev_t}" if L and note else (f"{dev_t}  {note_t}" if note else dev_t)
            b += (f'<text x="{350 if L else 750}" y="{y + 5}" font-size="14" '
                  f'text-anchor="{"end" if L else "start"}">{parts}</text>\n')
    (OUT / path).write_text(svg(1100, h, b, title + " with each pin labelled with where it connects"))


def w5500():
    b = text(20, 34, "W5500 module: 10-pin header", 20, weight="700")
    b += text(20, 58, "Two rows of five, as on the module.  Feed 3.3V only and leave 5V empty.", 13, MUTE)
    b += f'<rect x="455" y="80" width="190" height="260" rx="8" fill="{BOARD}"/>\n'
    b += text(550, 332, "W5500", 12, "#aab4c3", "middle")
    for i, row in enumerate(W5500):
        y = 110 + i * 44
        for j, (n, c, d) in enumerate(row):
            L = j == 0
            px, wx = (520, 380) if L else (580, 720)
            b += wire(px, y, wx, y, c)
            fill = "#ffffff" if c == "no" else COL[c]
            ring = COL[c] if c != "gnd" else "#ffffff"
            b += f'<rect x="{px - 10}" y="{y - 10}" width="20" height="20" rx="2" fill="{fill}" stroke="{ring}" stroke-width="2"/>\n'
            b += text(px - 18 if L else px + 18, y - 14, n, 12, "#ffffff", "end" if L else "start", "700")
            b += text(wx - 10 if L else wx + 10, y + 5, d, 15, COL[c], "end" if L else "start", "700")
            b += text(wx - 10 if L else wx + 10, y - 12, n, 11, MUTE, "end" if L else "start")
    (OUT / "w5500.svg").write_text(svg(1100, 360, b, "W5500 10-pin header with each pin's ESP32 connection"))


def power():
    def box(x, w, t, sub):
        return (f'<rect x="{x}" y="100" width="{w}" height="120" rx="6" fill="none" stroke="#111" stroke-width="2"/>\n'
                + text(x + w / 2, 90, t, 14, anchor="middle", weight="700")
                + text(x + w / 2, 244, sub, 12, MUTE, "middle"))
    b = text(20, 34, "Power from the inverter", 20, weight="700")
    b += text(20, 58, "The 3V3 rail feeds the ESP32, W5500, RS485 module and OLED.  "
                      "Leave VIN / 5V and USB unconnected while the inverter powers the box.", 13, MUTE)
    b += box(20, 150, "Inverter DB9", "female, where the dongle goes")
    b += box(430, 170, "Buck converter", "set to 3.3V before connecting")
    b += box(860, 190, "ESP32", "3V3 and GND pins")
    for x, y, t, a in ((40, 140, "pin 9  +5.9V", "start"), (40, 188, "pin 5  GND", "start"),
                       (452, 140, "IN+", "start"), (452, 188, "IN-", "start"),
                       (578, 140, "OUT+", "end"), (578, 188, "OUT-", "end"),
                       (1030, 140, "3V3 pin", "end"), (1030, 188, "GND pin", "end")):
        b += text(x, y, t, 13, anchor=a)
    b += wire(140, 136, 240, 136, "pwr") + text(190, 128, "+5.9V", 12, COL["pwr"], "middle", "700")
    b += f'<rect x="240" y="124" width="100" height="24" rx="4" fill="#fff" stroke="{COL["pwr"]}" stroke-width="2"/>\n'
    b += text(290, 141, "1A slow-blow", 12, COL["pwr"], "middle", "700")
    b += text(290, 164, "inline fuse", 11, MUTE, "middle")
    b += wire(340, 136, 448, 136, "pwr") + wire(140, 184, 448, 184, "gnd")
    b += wire(582, 136, 875, 136, "pwr") + text(700, 128, "3.3V", 12, COL["pwr"], "middle", "700")
    b += wire(582, 184, 875, 184, "gnd")
    b += (f'<line x1="800" y1="136" x2="800" y2="152" stroke="{COL["pwr"]}" stroke-width="2"/>'
          '<line x1="786" y1="152" x2="814" y2="152" stroke="#111" stroke-width="2"/>'
          '<path d="M786 162 q14 -8 28 0" fill="none" stroke="#111" stroke-width="2"/>'
          '<line x1="800" y1="158" x2="800" y2="184" stroke="#111" stroke-width="2"/>\n')
    b += text(822, 164, "470µF", 12, MUTE)
    (OUT / "power.svg").write_text(svg(1100, 270, b, "DB9 pin 9 through a 1A slow-blow fuse to a 3.3V buck "
                                       "converter feeding the ESP32 3V3 pin; DB9 pin 5 to ground"))


board("ESP32 DevKit V1, 30-pin", DEVKIT_30_LEFT, DEVKIT_30_RIGHT, "pinout-30pin.svg")
board("ESP32 DevKitC style, 38-pin", DEVKIT_38_LEFT, DEVKIT_38_RIGHT, "pinout-38pin.svg")
w5500()
power()
print("Wrote", ", ".join(p.name for p in sorted(OUT.glob("*.svg"))))

#!/usr/bin/env python3
"""
make_pinouts.py - draws the wiring diagrams in this folder from the pin lists below.

    python3 docs/make_pinouts.py

Writes pinout-30pin.svg, pinout-38pin.svg, w5500.svg, power.svg, holdup.svg, wiring-30pin.svg and
wiring-38pin.svg next to this script.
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
    ("VIN", "", "no", "Not used on DB9 power", ""),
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
    ("3V3", "", "pwr", "3.3V in from buck", "+ 1000µF, feeds modules"),
]

DEVKIT_38_LEFT = [
    ("3V3", "", "pwr", "3.3V in from buck", "+ 1000µF, feeds modules"),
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
    ("5V", "", "no", "Not used on DB9 power", ""),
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




# ------------------------------------------------------------------ shared drawing pieces

def lines(x, y, rows, size=13, fill="#111111", anchor="start", weight="400", gap=None):
    gap = gap or size + 4
    return "".join(text(x, y + i * gap, r, size, fill, anchor, weight) for i, r in enumerate(rows))


def wrap(t, n):
    out, cur = [], ""
    for w in t.split():
        if cur and len(cur) + 1 + len(w) > n:
            out.append(cur)
            cur = w
        else:
            cur = f"{cur} {w}" if cur else w
    return out + [cur]


class Sheet:
    """Wires are right-angled polylines.  Where a horizontal run crosses another wire's vertical run
    without joining it, the horizontal one hops over it, so a crossing can't be mistaken for a joint.
    A joint is always marked with a dot."""

    def __init__(self):
        self.wires, self.dots, self.under, self.over = [], [], "", ""

    def wire(self, pts, c, w=3, dash=False):
        self.wires.append((pts, c, w, dash))

    def dot(self, x, y, c):
        self.dots.append((x, y, c))

    def _verts(self):
        v = []
        for i, (pts, *_rest) in enumerate(self.wires):
            for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
                if x1 == x2:
                    v.append((i, x1, min(y1, y2), max(y1, y2)))
        return v

    def check(self, name):
        """Warn about a wire ending on another wire's run with no dot (an unmarked joint)."""
        segs = [(i, a, b) for i, (pts, *_r) in enumerate(self.wires) for a, b in zip(pts, pts[1:])]
        dots = {(x, y) for x, y, _c in self.dots}
        for i, (pts, *_r) in enumerate(self.wires):
            for (px, py) in (pts[0], pts[-1]):
                for j, (x1, y1), (x2, y2) in segs:
                    if j == i or (px, py) in dots:
                        continue
                    if (x1 == x2 == px and min(y1, y2) <= py <= max(y1, y2)) or \
                       (y1 == y2 == py and min(x1, x2) <= px <= max(x1, x2)):
                        print(f"  {name}: wire {i} ends on wire {j} at {px},{py} without a dot")

    def render(self):
        verts, out = self._verts(), ""
        for i, (pts, c, w, dash) in enumerate(self.wires):
            d = f"M{pts[0][0]} {pts[0][1]}"
            for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
                if y1 == y2 and x1 != x2:
                    s = 1 if x2 > x1 else -1
                    xs = sorted({vx for j, vx, a, b in verts if j != i and a < y1 < b
                                 and min(x1, x2) + 8 < vx < max(x1, x2) - 8}, reverse=s < 0)
                    for vx in xs:
                        d += f" L{vx - 6 * s} {y1} A6 6 0 0 {1 if s > 0 else 0} {vx + 6 * s} {y1}"
                d += f" L{x2} {y2}"
            extra = ' stroke-dasharray="6 4"' if dash else ""
            out += (f'<path d="{d}" fill="none" stroke="{COL.get(c, c)}" stroke-width="{w}" '
                    f'stroke-linejoin="round"{extra}/>\n')
        for x, y, c in self.dots:
            out += f'<circle cx="{x}" cy="{y}" r="5" fill="{COL[c]}"/>\n'
        return self.under + out + self.over


def mbox(x, y, w, h, c, dash=False):
    extra = ' stroke-dasharray="7 5"' if dash else ""
    return (f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="6" fill="#ffffff" '
            f'stroke="{COL.get(c, c)}" stroke-width="2"{extra}/>\n')


def mpin(x, y, name, side, c, size=12):
    """A module pin: a small square on the box edge, its name just inside the box."""
    out = f'<rect x="{x - 4}" y="{y - 4}" width="8" height="8" fill="{COL[c]}"/>\n'
    if side == "L":
        return out + text(x + 10, y + 4, name, size, weight="700")
    if side == "R":
        return out + text(x - 10, y + 4, name, size, anchor="end", weight="700")
    if side == "T":
        return out + text(x, y + 18, name, size, anchor="middle", weight="700")
    return out + text(x, y - 9, name, size, anchor="middle", weight="700")


def no_connect(x, y, name, side, note="leave empty"):
    """A module pin that must stay empty: grey square, a cross outside it, a grey note."""
    out = f'<rect x="{x - 4}" y="{y - 4}" width="8" height="8" fill="#ffffff" stroke="{COL["no"]}" stroke-width="1.5"/>\n'
    dx = 14 if side == "R" else -14
    out += (f'<path d="M{x + dx - 4} {y - 4}l8 8M{x + dx - 4} {y + 4}l8 -8" stroke="{COL["no"]}" '
            f'stroke-width="2"/>\n')
    if side == "R":
        out += text(x - 10, y + 4, name, 12, MUTE, "end", "700") + text(x + dx + 10, y + 4, note, 11, MUTE)
    else:
        out += text(x + 10, y + 4, name, 12, MUTE, weight="700") + text(x + dx - 10, y + 4, note, 11, MUTE, "end")
    return out


def cap(x, ytop, ybot, plus_bottom=True, kind="e", ctop="gnd", cbot="pwr"):
    """A capacitor standing between two horizontal wires.  kind 'e' = electrolytic: the flat plate is +,
    the curved plate (the stripe on the can) is -.  kind 'c' = ceramic, no polarity."""
    m = (ytop + ybot) / 2
    out = (f'<line x1="{x}" y1="{ytop}" x2="{x}" y2="{m - 4}" stroke="{COL[ctop]}" stroke-width="2"/>'
           f'<line x1="{x}" y1="{m + 4}" x2="{x}" y2="{ybot}" stroke="{COL[cbot]}" stroke-width="2"/>\n')
    flat_top = f'<line x1="{x - 11}" y1="{m - 4}" x2="{x + 11}" y2="{m - 4}" stroke="#111" stroke-width="2.5"/>'
    flat_bot = f'<line x1="{x - 11}" y1="{m + 4}" x2="{x + 11}" y2="{m + 4}" stroke="#111" stroke-width="2.5"/>'
    if kind == "c":
        return out + flat_top + flat_bot + "\n"
    if plus_bottom:
        curved = f'<path d="M{x - 11} {m - 8} Q{x} {m - 1} {x + 11} {m - 8}" fill="none" stroke="#111" stroke-width="2.5"/>'
        return out + curved + flat_bot + text(x - 13, m + 15, "+", 12, COL["pwr"], "end", "700") + "\n"
    curved = f'<path d="M{x - 11} {m + 8} Q{x} {m + 1} {x + 11} {m + 8}" fill="none" stroke="#111" stroke-width="2.5"/>'
    return out + flat_top + curved + text(x - 13, m - 7, "+", 12, COL["pwr"], "end", "700") + "\n"


def fuse(x, y, w=44):
    return (f'<rect x="{x}" y="{y - 9}" width="{w}" height="18" rx="9" fill="#ffffff" stroke="{COL["pwr"]}" stroke-width="2"/>'
            f'<line x1="{x + 6}" y1="{y}" x2="{x + w - 6}" y2="{y}" stroke="{COL["pwr"]}" stroke-width="1.5"/>\n')


def db9(x, y):
    """The inverter's DB9 plug (male) seen from the solder side: top row 5 4 3 2 1, bottom row 9 8 7 6.
    Returns the drawing and the positions of pins 5 and 9."""
    out = (f'<path d="M{x} {y}h150l-14 76h-122z" fill="#e9ecef" stroke="#111" stroke-width="2" '
           f'stroke-linejoin="round"/>\n')
    pos = {}
    for row, nums, x0, yy in ((0, (5, 4, 3, 2, 1), x + 25, y + 22), (1, (9, 8, 7, 6), x + 38, y + 54)):
        for k, n in enumerate(nums):
            px = x0 + k * 25
            pos[n] = (px, yy)
            c = {9: "pwr", 5: "gnd"}.get(n)
            fill = COL[c] if c else "#ffffff"
            out += f'<circle cx="{px}" cy="{yy}" r="9" fill="{fill}" stroke="{COL[c] if c else "#8a8a8a"}" stroke-width="1.5"/>'
            out += text(px, yy + 4, str(n), 10, "#ffffff" if c else MUTE, "middle", "700") + "\n"
    return out, pos


def diode(x, y, d="R", c="#111"):
    """Schottky diode symbol centred on x,y pointing d (R = current flows right, U = up).
    Anode at the triangle's flat side, cathode at the bar."""
    if d == "R":
        return (f'<path d="M{x - 9} {y - 10}L{x + 9} {y}L{x - 9} {y + 10}z" fill="{c}"/>'
                f'<path d="M{x + 9} {y - 11}v22M{x + 9} {y - 11}h-5M{x + 9} {y + 11}h5" stroke="{c}" '
                f'stroke-width="2.5" fill="none"/>\n')
    return (f'<path d="M{x - 10} {y + 9}L{x} {y - 9}L{x + 10} {y + 9}z" fill="{c}"/>'
            f'<path d="M{x - 11} {y - 9}h22M{x - 11} {y - 9}v5M{x + 11} {y - 9}v-5" stroke="{c}" '
            f'stroke-width="2.5" fill="none"/>\n')


def resistor_v(x, y1, y2, c="#111"):
    return (f'<rect x="{x - 8}" y="{y1}" width="16" height="{y2 - y1}" fill="#ffffff" stroke="{c}" '
            f'stroke-width="2.5"/>\n')


def supercap_v(x, ytop, ybot):
    m = (ytop + ybot) / 2
    return (f'<line x1="{x}" y1="{ytop}" x2="{x}" y2="{m - 5}" stroke="{COL["pwr"]}" stroke-width="3"/>'
            f'<line x1="{x}" y1="{m + 5}" x2="{x}" y2="{ybot}" stroke="{COL["gnd"]}" stroke-width="3"/>'
            f'<rect x="{x - 16}" y="{m - 8}" width="32" height="5" fill="#111"/>'
            f'<path d="M{x - 16} {m + 9} Q{x} {m + 1} {x + 16} {m + 9}" fill="none" stroke="#111" stroke-width="4"/>'
            + text(x - 20, m - 6, "+", 14, COL["pwr"], "end", "700") + "\n")


# ------------------------------------------------------------------ power.svg

def box(x, y, w, h, t, sub):
    return (f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="6" fill="none" stroke="#111" stroke-width="2"/>\n'
            + text(x + w / 2, y - 10, t, 14, anchor="middle", weight="700")
            + (text(x + w / 2, y + h + 22, sub, 12, MUTE, "middle") if sub else ""))


def power():

    # --- 1: the normal power path
    b = text(20, 34, "Power from the inverter", 20, weight="700")
    b += text(20, 58, "The 3V3 rail feeds the ESP32, W5500, RS485 module and OLED.  "
                      "Leave VIN / 5V and USB unconnected while the inverter powers the box.", 13, MUTE)
    b += box(20, 100, 150, 120, "Inverter DB9", "female, where the dongle goes")
    b += box(430, 100, 170, 120, "Buck converter", "set to 3.3V before connecting")
    b += box(860, 100, 190, 120, "ESP32", "3V3 and GND pins")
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
    b += wire(582, 136, 875, 136, "pwr") + text(650, 128, "3.3V", 12, COL["pwr"], "middle", "700")
    b += wire(582, 184, 875, 184, "gnd")
    b += text(650, 206, "short, thick wires", 11, MUTE, "middle")
    b += cap(770, 136, 184, plus_bottom=False) + text(760, 108, "1000µF 10V", 11, MUTE, "middle")
    b += cap(820, 136, 184, kind="c", ctop="pwr", cbot="gnd") + text(830, 108, "100nF", 11, MUTE, "middle")
    b += text(795, 244, "both close to the ESP32", 11, MUTE, "middle")
    for cx in (770, 820):
        b += f'<circle cx="{cx}" cy="136" r="4" fill="{COL["pwr"]}"/><circle cx="{cx}" cy="184" r="4" fill="{COL["gnd"]}"/>\n'

    # --- 3: USB or a 5V supply instead
    y1 = 300
    b += f'<line x1="20" y1="{y1 - 20}" x2="1080" y2="{y1 - 20}" stroke="#d0d4da" stroke-width="1"/>\n'
    b += text(20, y1 + 14, "Alternative: power from USB or a 5V supply", 17, weight="700")
    b += box(20, y1 + 60, 210, 50, "USB charger or computer", "")
    b += box(20, y1 + 160, 210, 74, "5V supply, at least 1A", "")
    b += text(40, y1 + 190, "+5V", 13) + text(40, y1 + 222, "GND", 13)
    b += box(480, y1 + 50, 230, 194, "ESP32 board", "")
    b += f'<rect x="480" y="{y1 + 70}" width="44" height="30" rx="3" fill="{SHIELD}"/>\n'
    b += text(502, y1 + 89, "USB", 11, "#2a2e35", "middle", "700")
    b += text(694, y1 + 190, "5V / VIN pin", 13, anchor="end") + text(694, y1 + 222, "GND pin", 13, anchor="end")
    b += text(540, y1 + 120, "its own regulator", 12, MUTE) + text(540, y1 + 136, "→ 3V3 pin → modules", 12, MUTE)
    b += f'<path d="M230 {y1 + 85}H480" stroke="#555" stroke-width="5" fill="none"/>\n'
    b += text(355, y1 + 76, "USB cable", 12, MUTE, "middle")
    b += wire(230, y1 + 186, 480, y1 + 186, "pwr") + wire(230, y1 + 218, 480, y1 + 218, "gnd")
    b += text(355, y1 + 140, "or", 14, MUTE, "middle", "700")
    note = ("Then leave the DB9 power unconnected (no buck, no fuse).  The board's regulator supplies the "
            "modules from its 3V3 pin: about 0.5W of heat with the W5500.  USB or 5V, never both, and never "
            "together with the DB9.")
    b += lines(750, y1 + 70, wrap(note, 44), 13, MUTE)
    h = y1 + 270
    (OUT / "power.svg").write_text(svg(1100, h, b, "Power: DB9 pin 9 through a 1A slow-blow fuse to a 3.3V buck "
                                       "converter feeding the ESP32 3V3 pin; or USB / a 5V supply instead"))


# ------------------------------------------------------------------ holdup.svg

def holdup():
    y0 = 20
    b = ""
    b += text(20, y0 + 14, "Hold-up supercapacitor: ride through the inverter switching the DB9 off", 17, weight="700")
    b += text(20, y0 + 36, "Only needed without a LAN / cloud connection.  It goes between the fuse and the buck's IN+; "
                           "everything else stays as in power.svg.", 13, MUTE)
    top, gnd = y0 + 110, y0 + 330                       # the +5.9V run and the ground run
    b += box(20, top - 30, 120, gnd - top + 60, "Inverter DB9", "")
    b += text(40, top + 4, "pin 9", 13) + text(40, gnd + 4, "pin 5", 13)
    b += box(760, top - 30, 130, gnd - top + 60, "Buck converter", "works down to 4.5V in")
    b += text(780, top + 4, "IN+", 13) + text(780, gnd + 4, "IN-", 13)
    b += text(870, top + 4, "OUT+", 13, anchor="end") + text(870, gnd + 4, "OUT-", 13, anchor="end")
    b += text(825, (top + gnd) / 2 + 4, "→ ESP32 3V3", 12, MUTE, "middle")
    b += text(825, (top + gnd) / 2 + 20, "as in power.svg", 12, MUTE, "middle")
    node = 560
    s = Sheet()
    s.wire([(140, top), (190, top)], "pwr")
    s.wire([(234, top), (300, top)], "pwr")             # fuse -> D1
    s.wire([(318, top), (390, top)], "pwr")             # D1 -> D2
    s.wire([(408, top), (760, top)], "pwr")             # D2 -> buck input node -> IN+
    s.wire([(140, gnd), (760, gnd)], "gnd")
    s.wire([(node, top), (node, top + 40)], "pwr")
    s.wire([(node - 40, top + 40), (node + 40, top + 40)], "pwr")
    s.wire([(node - 40, top + 40), (node - 40, top + 62)], "pwr")
    s.wire([(node - 40, top + 112), (node - 40, top + 140)], "pwr")
    s.wire([(node + 40, top + 40), (node + 40, top + 66)], "pwr")
    s.wire([(node + 40, top + 86), (node + 40, top + 140)], "pwr")
    s.wire([(node - 40, top + 140), (node + 40, top + 140)], "pwr")
    s.wire([(node, top + 140), (node, top + 160)], "pwr")
    s.dot(node, top, "pwr")
    s.dot(node, top + 40, "pwr")
    s.dot(node, top + 140, "pwr")
    s.dot(node, gnd, "gnd")
    b += s.render()
    b += fuse(190, top) + text(212, top - 16, "1A slow-blow", 11, COL["pwr"], "middle", "700")
    b += diode(309, top) + diode(399, top)
    b += text(354, top - 20, "2 × 1N5819 in series", 11, weight="700", anchor="middle")
    b += text(354, top + 28, "band (cathode) towards the buck", 11, MUTE, "middle")
    b += text(node, top - 14, "buck input", 12, weight="700", anchor="middle")
    b += resistor_v(node - 40, top + 62, top + 112) + text(node - 54, top + 92, "22Ω 1W", 12, weight="700", anchor="end")
    b += diode(node + 40, top + 76, "U") + text(node + 56, top + 74, "1N5819", 12, weight="700")
    b += text(node + 56, top + 90, "anode at the", 11, MUTE) + text(node + 56, top + 104, "supercap +", 11, MUTE)
    b += supercap_v(node, top + 160, gnd)
    b += text(node + 22, top + 138, "Supercap 1.5F:", 12, weight="700")
    b += text(node + 22, top + 154, "2 x 3F 3.0V", 12, weight="700")
    b += text(node + 22, top + 168, "in series, low ESR,", 11, MUTE)
    b += text(node + 22, top + 182, "1k across each cell", 11, MUTE)
    b += (f'<rect x="270" y="{top - 52}" width="420" height="{gnd - top + 72}" rx="8" fill="none" '
          f'stroke="{COL["no"]}" stroke-width="2" stroke-dasharray="8 6"/>\n')
    b += text(280, gnd - 6, "optional hold-up", 11, COL["no"], weight="700")
    note = ("Charges through 22Ω (limits the surge from the inverter), discharges through the diode.  "
            "The two series diodes keep the cells below their 6V rating.  Use low-ESR cylindrical cells, not coin-stack backup caps.  "
            "The buck must work down to 4.5V in.")
    b += lines(20, gnd + 84, wrap(note, 150), 13, MUTE)

    h = gnd + 130
    (OUT / "holdup.svg").write_text(svg(1100, h, b, "Hold-up: two Schottky diodes from the fuse, a 22 ohm charge "
                                        "resistor with a bypass diode, and a 1.5F supercapacitor at the buck's input"))


# ------------------------------------------------------------------ wiring-30pin.svg / wiring-38pin.svg

DY = 44                          # pin pitch on the drawing
BX, BW = 520, 320                # ESP32 board
PL, PR = BX + 16, BX + BW - 16   # left / right pin centres
XM, WM = 910, 180                # right-hand module column (OLED, W5500, RS485)
LANE_IN, LANE_OUT = 866, 882     # lanes for wires that jog up (OLED) or down (RS485)
NAV_RISE = 850                   # where the navigation RST wire comes up to GPIO15
RST_RISE = 1435                  # where GPIO13 comes up to the W5500's RST
RAIL_IN, RAIL_OUT = 1460, 1485   # the 3V3 / GND rails down the right-hand side
NAV_X, NAV_W = 150, 180
GP13_X = 480                     # GPIO13 leaves the left side here


def in_board_note(silk, gp, c):
    if c != "no":
        if gp in ("12", "15"):
            return f"GPIO{gp}, switch only"
        return f"GPIO{gp}" if gp else ""
    if silk == "EN":
        return "don't connect"
    if gp in ("36", "39", "34", "35"):
        return f"GPIO{gp} spare"
    if gp in ("1", "3"):
        return "USB serial"
    if gp == "2":
        return "LED, leave"
    if gp == "0":
        return "BOOT, leave"
    if gp in ("6", "7", "8", "9", "10", "11"):
        return "flash: never"
    if silk in ("VIN", "5V"):
        return "not used ¹"
    return ""


def esp_board(left, right, y0):
    n = max(len(left), len(right))
    top, btm = y0 - 110, y0 + (n - 1) * DY + 60
    cx = BX + BW / 2
    b = f'<rect x="{BX}" y="{top}" width="{BW}" height="{btm - top}" rx="10" fill="{BOARD}"/>\n'
    b += f'<rect x="{cx - 80}" y="{top + 12}" width="160" height="62" rx="4" fill="{SHIELD}"/>\n'
    b += (f'<path d="M{cx - 54} {top + 22}h18v18h18v-18h18v18h18v-18h18v18h18v-18h4" fill="none" '
          f'stroke="#3a3f47" stroke-width="3"/>\n')
    b += text(cx, top + 66, "ESP-WROOM-32", 12, "#2a2e35", "middle", "700")
    b += f'<rect x="{cx - 35}" y="{btm - 26}" width="70" height="44" rx="4" fill="{SHIELD}"/>\n'
    b += text(cx, btm + 2, "USB", 12, "#2a2e35", "middle", "700")
    bg, b = b, ""
    for L, pins in ((True, left), (False, right)):
        for i, (silk, gp, c, _dev, _note) in enumerate(pins):
            y = y0 + i * DY
            px = PL if L else PR
            fill = "#ffffff" if c == "no" else COL[c]
            ring = COL[c] if c != "gnd" else "#ffffff"
            b += f'<circle cx="{px}" cy="{y}" r="7" fill="{fill}" stroke="{ring}" stroke-width="2"/>\n'
            b += f'<circle cx="{px}" cy="{y}" r="2.5" fill="{BOARD}"/>\n'
            b += text(px + 14 if L else px - 14, y + 4, silk, 12, "#ffffff", "start" if L else "end", "700")
            note = in_board_note(silk, gp, c)
            if note:
                b += text(px + 48 if L else px - 48, y + 4, note, 11,
                          "#8f9bb0" if c == "no" else "#c8d2e0", "start" if L else "end")
    return bg, b, top, btm


def find(pins, y0, gp=None, silk=None):
    hits = [y0 + i * DY for i, p in enumerate(pins) if (gp is not None and p[1] == gp) or (silk and p[0] == silk)]
    assert hits, (gp, silk)
    return hits


def wiring(title, left, right, path):
    top_power = left[0][0] == "3V3"          # 38-pin: 3V3 is the first left pin; 30-pin: last right pin
    y0 = 470 if top_power else 300
    L = lambda gp: find(left, y0, gp)[0]
    R = lambda gp: find(right, y0, gp)[0]
    s = Sheet()
    o = ""                                     # things drawn over the wires

    # Pins from include/pins.h
    r_mosi, r_miso, r_sclk, r_scs, r_int = R("23"), R("19"), R("18"), R("5"), R("4")
    r_scl, r_sda, r_tx2, r_rx2, r_bk = R("22"), R("21"), R("17"), R("16"), R("15")
    l_up, l_dwn, l_lft, l_rht, l_mid, l_set = L("32"), L("25"), L("26"), L("27"), L("14"), L("12")
    l_13, l_33 = L("13"), L("33")
    l_gnd = find(left, y0, silk="GND")[0]
    n = max(len(left), len(right))
    last = y0 + (n - 1) * DY
    inner_gnd = [y for y in find(right, y0, silk="GND") if r_mosi < y < r_int]   # a GND inside the W5500's run

    board, pins, btop, bbtm = esp_board(left, right, y0)

    # ---- W5500 (straight across)
    w_top, w_bot = r_mosi - 22, r_int + 22
    o += mbox(XM, w_top, WM, w_bot - w_top, "eth")
    for y, nm in ((r_mosi, "MOSI"), (r_miso, "MISO"), (r_sclk, "SCLK"), (r_scs, "SCS"), (r_int, "INT")):
        s.wire([(PR, y), (XM, y)], "eth")
        o += mpin(XM, y, nm, "L", "eth")
    xr = XM + WM
    right_pins = [("5V", None), ("3.3V", "pwr"), ("GND", "gnd"), ("NC", None)] if not inner_gnd else \
                 [("3.3V", "pwr"), ("5V", None), ("NC", None)]
    w_pwr = {}
    for k, (nm, c) in enumerate(right_pins):
        y = r_mosi + (k + 1) * DY
        if c:
            o += mpin(xr, y, nm, "R", c)
            w_pwr[nm] = y
        else:
            o += no_connect(xr, y, nm, "R")
    if inner_gnd:
        s.wire([(PR, inner_gnd[0]), (XM, inner_gnd[0])], "gnd")
        o += mpin(XM, inner_gnd[0], "GND", "L", "gnd")
    y_wrst = r_scs + 2 * DY
    o += mpin(xr, y_wrst, "RST", "R", "eth")
    o += text(XM + WM / 2, w_bot - 52, "W5500", 15, COL["eth"], "middle", "700")
    o += text(XM + WM / 2, w_bot - 35, "Ethernet module", 12, MUTE, "middle")
    # RJ45 and where it goes
    jy0, jy1 = r_miso - 16, r_scs + 16
    o += f'<rect x="{xr}" y="{jy0}" width="34" height="{jy1 - jy0}" rx="3" fill="{SHIELD}" stroke="#555" stroke-width="1.5"/>\n'
    o += text(xr + 17, (jy0 + jy1) / 2 + 4, "RJ45", 10, "#2a2e35", "middle", "700")
    jm = (jy0 + jy1) / 2
    o += f'<path d="M{xr + 34} {jm}H{xr + 60}" stroke="#555" stroke-width="5"/>\n'
    o += lines(xr + 68, jm - 4, ["crossover adapter or cable", "to the inverter's LAN port"], 13, "#333", gap=17)

    # ---- OLED above the W5500 (its two wires hop over MOSI)
    o_bot = w_top - 16
    o_top = o_bot - 122
    y_scl, y_sda = o_bot - 40, o_bot - 16
    o += mbox(XM, o_top, WM, o_bot - o_top, "oled")
    s.wire([(PR, r_scl), (LANE_IN, r_scl), (LANE_IN, y_scl), (XM, y_scl)], "oled")
    s.wire([(PR, r_sda), (LANE_OUT, r_sda), (LANE_OUT, y_sda), (XM, y_sda)], "oled")
    o += mpin(XM, y_scl, "SCL", "L", "oled") + mpin(XM, y_sda, "SDA", "L", "oled")
    o += text(XM + 82, o_top + 46, "OLED", 15, COL["oled"], "middle", "700")
    o += text(XM + 82, o_top + 62, "1.3\" SH1106, I2C", 11, MUTE, "middle")

    # ---- RS485 below the W5500 (its two wires hop over INT)
    s_top = w_bot + 14
    y_rxd, y_txd, s_bot = s_top + 24, s_top + 50, s_top + 80
    o += mbox(XM, s_top, WM, s_bot - s_top, "rs")
    s.wire([(PR, r_tx2), (LANE_OUT, r_tx2), (LANE_OUT, y_rxd), (XM, y_rxd)], "rs")
    s.wire([(PR, r_rx2), (LANE_IN, r_rx2), (LANE_IN, y_txd), (XM, y_txd)], "rs")
    o += mpin(XM, y_rxd, "RXD", "L", "rs") + mpin(XM, y_txd, "TXD", "L", "rs")
    o += mpin(xr, y_rxd, "A+", "R", "rs") + mpin(xr, y_txd, "B-", "R", "rs")
    o += text(XM + WM / 2, s_top + 19, "RS485", 14, COL["rs"], "middle", "700")
    o += text(XM + WM / 2, s_top + 35, "auto-direction", 11, MUTE, "middle")
    x_rsv, x_rsg = XM + 75, XM + 130            # its VCC / GND on the bottom edge
    o += mpin(x_rsv, s_bot, "VCC", "B", "pwr") + mpin(x_rsg, s_bot, "GND", "B", "gnd")
    # RJ45 breakout to the inverter's RS485 port
    bx0, bx1 = xr + 30, xr + 160
    o += text((bx0 + bx1) / 2, s_top - 8, "RJ45 breakout", 13, COL["rs"], "middle", "700")
    o += mbox(bx0, s_top, bx1 - bx0, s_bot - s_top, "rs")
    s.wire([(xr, y_rxd), (bx0, y_rxd)], "rs")
    s.wire([(xr, y_txd), (bx0, y_txd)], "rs")
    o += mpin(bx0, y_rxd, "pin 5  blue/white", "L", "rs", 11) + mpin(bx0, y_txd, "pin 4  blue", "L", "rs", 11)
    o += f'<path d="M{bx1} {(y_rxd + y_txd) / 2}H{bx1 + 16}" stroke="#555" stroke-width="5"/>\n'
    o += lines(bx1 + 22, y_rxd + 2, ["network cable", "to the inverter's", "RS485 port"], 12, "#333", gap=15)

    # ---- navigation module on the left
    l_rst = max(l_gnd, l_13) + DY
    n_top, n_bot = l_up - 30, l_rst + 26
    o += mbox(NAV_X, n_top, NAV_W, n_bot - n_top, "nav")
    o += lines(NAV_X + 12, n_top + 24, ["Navigation", "module, 8-pin"], 13, COL["nav"], weight="700", gap=16)
    o += lines(NAV_X + 12, n_top + 84, ["5-way joystick", "+ SET and RST", "", "plain switches", "to COM:", "no resistors,", "no VCC pin"], 11, MUTE, gap=14)
    nx = NAV_X + NAV_W
    for y, nm in ((l_up, "UP"), (l_dwn, "DWN"), (l_lft, "LFT"), (l_rht, "RHT"), (l_mid, "MID"), (l_set, "SET")):
        s.wire([(nx, y), (PL, y)], "nav")
        o += mpin(nx, y, nm, "R", "nav")
    s.wire([(nx, l_gnd), (PL, l_gnd)], "gnd")
    o += mpin(nx, l_gnd, "COM", "R", "gnd")
    o += mpin(nx, l_rst, "RST", "R", "nav")
    # DE/RE, only for MAX485-style boards
    s.wire([(PL, l_33), (PL - 50, l_33)], "rs", 2, dash=True)
    o += text(PL - 56, l_33 + 4, "DE+RE, MAX485 only", 11, COL["rs"], "end")

    # ---- the two wires that cross under the board
    ych1, ych2 = bbtm + (175 if not top_power else 50), bbtm + (200 if not top_power else 75)
    s.wire([(PL, l_13), (GP13_X, l_13), (GP13_X, ych1), (RST_RISE, ych1), (RST_RISE, y_wrst), (xr, y_wrst)], "eth")
    s.wire([(nx, l_rst), (nx + 40, l_rst), (nx + 40, ych2), (NAV_RISE, ych2), (NAV_RISE, r_bk), (PR, r_bk)], "nav")
    o += text(BX + 40, ych1 - 6, "GPIO13 → W5500 RST", 11, COL["eth"], weight="700")
    o += text(BX + 40, ych2 - 6, "navigation RST → GPIO15 (Back)", 11, COL["nav"], weight="700")

    # ---- power
    if not top_power:
        # 30-pin: 3V3 and GND are the last two right-hand pins; the buck sits just below them
        y_g = find(right, y0, silk="GND")[-1]
        y_v = find(right, y0, silk="3V3")[0]
        yt_v, yt_g = o_top + 24, o_top + 50                # rails along the top into the OLED
        s.wire([(PR, y_g), (RAIL_IN, y_g), (RAIL_IN, yt_g), (xr, yt_g)], "gnd", 4)
        s.wire([(PR, y_v), (RAIL_OUT, y_v), (RAIL_OUT, yt_v), (xr, yt_v)], "pwr", 4)
        o += mpin(xr, yt_v, "VCC", "R", "pwr") + mpin(xr, yt_g, "GND", "R", "gnd")
        s.wire([(xr, w_pwr["3.3V"]), (RAIL_OUT, w_pwr["3.3V"])], "pwr")
        s.wire([(xr, w_pwr["GND"]), (RAIL_IN, w_pwr["GND"])], "gnd")
        s.dot(RAIL_OUT, w_pwr["3.3V"], "pwr")
        s.dot(RAIL_IN, w_pwr["GND"], "gnd")
        s.wire([(x_rsv, s_bot), (x_rsv, y_v)], "pwr")
        s.wire([(x_rsg, s_bot), (x_rsg, y_g)], "gnd")
        s.dot(x_rsv, y_v, "pwr")
        s.dot(x_rsg, y_g, "gnd")
        o += text(xr + 20, yt_v - 7, "3V3 rail, from the ESP32's 3V3 pin", 11, COL["pwr"], weight="700")
        o += text(xr + 20, yt_g - 7, "GND rail, from the ESP32's GND pin", 11, COL["gnd"], weight="700")
        # capacitors right at the ESP32's 3V3 / GND pins
        for cx, kind in ((878, "e"), (908, "c")):
            o += cap(cx, y_g, y_v, kind=kind)
            s.dot(cx, y_g, "gnd")
            s.dot(cx, y_v, "pwr")
        o += lines(860, y_v + 22, ["1000µF 10V + 100nF,", "close to the ESP32", "(stripe / - to GND)"], 11, MUTE, gap=14)
        # buck, fuse and DB9
        k_x, k_y, k_w, k_h = 960, y_v + 74, 150, 86
        x_op, x_om = k_x + 40, k_x + 100
        y_in_m, y_in_p = k_y + 30, k_y + 64
        o += mbox(k_x, k_y, k_w, k_h, "#111")
        o += mpin(x_op, k_y, "OUT+", "T", "pwr", 11) + mpin(x_om, k_y, "OUT-", "T", "gnd", 11)
        o += mpin(k_x + k_w, y_in_m, "IN-", "R", "gnd", 11) + mpin(k_x + k_w, y_in_p, "IN+", "R", "pwr", 11)
        o += lines(k_x + 12, k_y + 50, ["Buck", "converter", "set to 3.3V"], 11, "#111", weight="700", gap=13)
        s.wire([(x_op, k_y), (x_op, y_v)], "pwr", 6)
        s.wire([(x_om, k_y), (x_om, y_g)], "gnd", 6)
        s.dot(x_op, y_v, "pwr")
        s.dot(x_om, y_g, "gnd")
        o += lines(x_om + 14, y_v + 26, ["OUT+ / OUT-: short, thick,", "direct to the ESP32"], 11, "#111", weight="700", gap=14)
        d_x = k_x + k_w + 80
        dsvg, dp = db9(d_x, y_in_m - 22)
        o += dsvg
        f_x = k_x + k_w + 18
        s.wire([dp[5], (k_x + k_w, y_in_m)], "gnd")
        s.wire([dp[9], (f_x + 44, y_in_p)], "pwr")
        s.wire([(f_x, y_in_p), (k_x + k_w, y_in_p)], "pwr")
        o += fuse(f_x, y_in_p)
        o += text(f_x + 22, y_in_p + 24, "1A slow-blow", 11, COL["pwr"], "middle", "700")
        o += lines(d_x + 75, y_in_m + 76, ["Inverter DB9 plug (male), solder side:", "pin 9 = +5.9V, pin 5 = GND"],
                   11, "#111", "middle", gap=14)
        h = ych2 + 30
        notes_box = (20, 110, 450, n_top - 132)
    else:
        # 38-pin: 3V3 is the first left-hand pin, GND the first right-hand one; the buck sits above
        y_v, y_g = find(left, y0, silk="3V3")[0], find(right, y0, silk="GND")[0]
        yb, yrr = 190, 300                                # black and red rails across the top
        k_x, k_y = 300, 160
        dsvg, dp = db9(20, 160)
        o += dsvg
        o += lines(20, 122, ["Inverter DB9 plug (male), solder side:", "pin 9 = +5.9V, pin 5 = GND"], 11, "#111", gap=14)
        o += mbox(k_x, k_y, 140, 110, "#111")
        o += mpin(k_x, yb, "IN-", "L", "gnd", 11) + mpin(k_x, 240, "IN+", "L", "pwr", 11)
        o += mpin(k_x + 140, yb, "OUT-", "R", "gnd", 11) + mpin(k_x + 140, 240, "OUT+", "R", "pwr", 11)
        o += lines(k_x + 70, k_y + 50, ["Buck", "set to 3.3V"], 11, "#111", "middle", "700", gap=13)
        s.wire([dp[5], (dp[5][0], 148), (k_x - 20, 148), (k_x - 20, yb), (k_x, yb)], "gnd")
        s.wire([dp[9], (dp[9][0], 262), (150, 262)], "pwr")
        s.wire([(194, 262), (k_x - 20, 262), (k_x - 20, 240), (k_x, 240)], "pwr")
        o += fuse(150, 262) + text(172, 286, "1A slow-blow", 11, COL["pwr"], "middle", "700")
        # OUT- to the GND pin at the top right, then on as the GND rail; OUT+ down to the 3V3 pin
        s.wire([(k_x + 140, yb), (NAV_RISE, yb), (NAV_RISE, y_g), (PR, y_g)], "gnd", 6)
        s.wire([(k_x + 140, 240), (500, 240), (500, y_v), (PL, y_v)], "pwr", 6)
        o += text(k_x + 150, yb - 8, "OUT+ / OUT-: short, thick, direct to the ESP32", 11, "#111", weight="700")
        s.wire([(NAV_RISE, yb), (RAIL_OUT, yb), (RAIL_OUT, s_bot + 51), (x_rsg, s_bot + 51), (x_rsg, s_bot)], "gnd", 4)
        s.wire([(500, yrr), (RAIL_IN, yrr), (RAIL_IN, s_bot + 26), (x_rsv, s_bot + 26), (x_rsv, s_bot)], "pwr", 4)
        s.dot(NAV_RISE, yb, "gnd")
        s.dot(500, yrr, "pwr")
        o += text(1110, yb - 8, "GND rail, from the ESP32's GND pin", 11, COL["gnd"], weight="700")
        o += text(1110, yrr - 8, "3V3 rail, from the ESP32's 3V3 pin", 11, COL["pwr"], weight="700")
        # OLED power from the rails above it
        x_ov, x_og = XM + 120, XM + 158
        o += mpin(x_ov, o_top, "VCC", "T", "pwr") + mpin(x_og, o_top, "GND", "T", "gnd")
        s.wire([(x_ov, o_top), (x_ov, yrr)], "pwr")
        s.wire([(x_og, o_top), (x_og, yb)], "gnd")
        s.dot(x_ov, yrr, "pwr")
        s.dot(x_og, yb, "gnd")
        s.wire([(xr, w_pwr["3.3V"]), (RAIL_IN, w_pwr["3.3V"])], "pwr")
        s.dot(RAIL_IN, w_pwr["3.3V"], "pwr")
        # capacitors across the rails, just above the board
        for cx, kind in ((610, "e"), (640, "c")):
            o += cap(cx, yb, yrr, kind=kind)
            s.dot(cx, yb, "gnd")
            s.dot(cx, yrr, "pwr")
        o += lines(662, yb + 46, ["1000µF 10V + 100nF,", "close to the ESP32", "(stripe / - to GND)"], 11, MUTE, gap=14)
        h = ych2 + 30
        notes_box = (20, yrr + 24, 450, n_top - yrr - 44)

    # ---- notes
    nx0, ny0, nw, nh = notes_box
    o += f'<rect x="{nx0}" y="{ny0}" width="{nw}" height="{nh}" rx="8" fill="#f6f7f9" stroke="#d0d4da"/>\n'
    o += text(nx0 + 14, ny0 + 24, "Notes", 14, weight="700")
    notes = ["Power from the DB9 OR USB, never both.",
             "A dot joins wires; a hop crosses without joining.",
             "Pins are named as printed on each module; their order on your module may differ.",
             "Navigation keys are plain switches to COM, no resistors.  Never wire its RST to the "
             "ESP32's EN pin; nothing with a pull-up on GPIO12.",
             "MAX485 boards with DE/RE: DE+RE → GPIO33 (not used on auto-direction boards).",
             "Inverter RS485 port on a SMILE-B3: A+ = RJ45 pin 5 (blue/white), B- = pin 4 (blue).",
             f"¹ {'VIN' if not top_power else '5V'} pin: not used when powered from the DB9.",
             "W5500: 3.3V only, 5V and NC pins empty.  Header layout: w5500.svg."]
    yy = ny0 + 46
    for t in notes:
        for k, ln in enumerate(wrap(t, 62)):
            o += text(nx0 + 14, yy, ("•  " if k == 0 else "    ") + ln, 12, "#333")
            yy += 16
        yy += 4
    assert yy < ny0 + nh + 6, f"notes overflow in {path}: {yy} > {ny0 + nh}"

    s.check(path)
    head = text(20, 34, f"Wiring: {title}", 20, weight="700")
    head += text(20, 58, "Every wire, for building from scratch.  Seen from above, USB at the bottom.  "
                         "Module pins are named as printed on each module.", 13, MUTE)
    head += legend(88)
    (OUT / path).write_text(svg(1500, h, head + board + s.render() + pins + o,
                                f"Complete wiring of the {title} board with every module"))


board("ESP32 DevKit V1, 30-pin", DEVKIT_30_LEFT, DEVKIT_30_RIGHT, "pinout-30pin.svg")
board("ESP32 DevKitC style, 38-pin", DEVKIT_38_LEFT, DEVKIT_38_RIGHT, "pinout-38pin.svg")
w5500()
power()
holdup()
wiring("ESP32 DevKit V1, 30-pin", DEVKIT_30_LEFT, DEVKIT_30_RIGHT, "wiring-30pin.svg")
wiring("ESP32 DevKitC style, 38-pin", DEVKIT_38_LEFT, DEVKIT_38_RIGHT, "wiring-38pin.svg")
print("Wrote", ", ".join(p.name for p in sorted(OUT.glob("*.svg"))))

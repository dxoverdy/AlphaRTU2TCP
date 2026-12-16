#!/usr/bin/env python3
"""
register_survey.py - read every AlphaESS register in a register list over Modbus TCP and record
exactly what was sent and received.  READ ONLY: function 03 only, nothing is ever written.

    python3 tools/register_survey.py <host> <Definitions.h> <out.json>

The register list is Alpha2MQTT's src/Definitions.h (AlphaESS Modbus register list V1.23):
    #define REG_<NAME>   0x0102   // <scale/notes>   // <2|4|N> Bytes   // <type>
"""
import json, re, socket, struct, sys, time

host, defs, out = sys.argv[1], sys.argv[2], sys.argv[3]
UNIT = 0x55
line_re = re.compile(r'^#define\s+(REG_\w+)\s+(0x[0-9A-Fa-f]+)\s*//\s*(.*?)\s*//\s*(\d+)\s*Bytes?\s*//\s*(.*)$')

regs = []
for line in open(defs, encoding="utf-8", errors="replace"):
    m = line_re.match(line.strip().replace("\t", " "))
    if m:
        name, addr, note, size, typ = m.groups()
        regs.append(dict(name=name, addr=int(addr, 16), note=" ".join(note.split()), bytes=int(size), type=" ".join(typ.split())))

tid = 0
def request(pdu):
    global tid
    tid = (tid + 1) & 0xFFFF
    adu = struct.pack(">HHHB", tid, 0, len(pdu) + 1, UNIT) + pdu
    s = socket.create_connection((host, 502), timeout=10)
    t0 = time.time()
    s.sendall(adu)
    reply = b""
    while len(reply) < 6 or len(reply) < 6 + struct.unpack(">H", reply[4:6])[0]:
        chunk = s.recv(300)
        if not chunk:
            break
        reply += chunk
    ms = (time.time() - t0) * 1000
    s.close()
    return adu, reply, ms

def scale_of(note):
    m = re.match(r'^\s*([0-9]*\.?[0-9]+)\s*([A-Za-z%]*)', note)
    return (float(m.group(1)), m.group(2)) if m else (None, "")

results = []
for r in regs:
    count = max(1, r["bytes"] // 2)
    pdu = struct.pack(">BHH", 3, r["addr"], count)
    try:
        adu, reply, ms = request(pdu)
    except Exception as e:
        results.append(dict(r, request="", reply="", error=str(e)))
        continue
    entry = dict(r, request=adu.hex(" "), reply=reply.hex(" "), ms=round(ms))
    body = reply[7:]
    if len(body) < 2 or body[0] != 3:
        entry["exception"] = f"{body[1]:#04x}" if len(body) > 1 else "short reply"
    else:
        data = body[2:2 + body[1]]
        t = r["type"].lower()
        if "char" in t or "ascii" in t or r["bytes"] > 4:
            raw = data.decode("ascii", "replace").strip("\x00 ")
            entry["raw"] = raw
        else:
            u = int.from_bytes(data, "big")
            signed = not t.startswith("unsigned") and ("short" in t or "int" in t)
            if signed and u >= 1 << (8 * len(data) - 1):
                u -= 1 << (8 * len(data))
            entry["raw"] = u
            f, unit = scale_of(r["note"])
            if f is not None and unit:
                entry["scaled"] = f"{u * f:g} {unit.replace('bit', '').rstrip('/')}"
    results.append(entry)
    time.sleep(0.05)

json.dump(results, open(out, "w"), indent=1)
ok = sum(1 for x in results if "raw" in x)
print(f"{len(results)} registers: {ok} read, {sum(1 for x in results if 'exception' in x)} exceptions, {sum(1 for x in results if 'error' in x)} errors")

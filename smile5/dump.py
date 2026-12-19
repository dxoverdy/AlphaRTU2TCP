#!/usr/bin/env python3
"""dump.py - read every holding register an inverter will give up, through AlphaRTU2TCP's gateway.

Read-only: function 03 and nothing else (see mb.py).  The AlphaESS inverters stay silent for
registers they don't have, and the gateway turns that into exception 11 after ~1.4s, so:
  1. sweep 0x0000-0xFFFF in blocks of 125;
  2. in 0x0000-0x2FFF, try each dead block again in 16-register pieces (a short table can sit
     inside a block that runs off its ends);
  3. wherever a live area meets a dead one, find the exact edge by binary search.
Results go to gitexcluded/dump.json ({"0x0000": value, ...}) as it goes, so it can be stopped and resumed.
(gitexcluded/ is kept out of git: a dump contains the unit's serial number.)

    python3 dump.py [host]
"""
import json, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from mb import Client

OUT = Path(__file__).parent / "gitexcluded" / "dump.json"
OUT.parent.mkdir(exist_ok=True)
host = sys.argv[1] if len(sys.argv) > 1 else "192.168.1.145"
c = Client(host)
regs = {int(k, 16): v for k, v in json.loads(OUT.read_text()).items()} if OUT.exists() else {}
tried = set()            # (start, count) already read without success
started = time.time()


def log(*a):
    print(f"{time.time() - started:7.0f}s", *a, flush=True)


def save():
    OUT.write_text(json.dumps({f"0x{a:04X}": regs[a] for a in sorted(regs)}, indent=0))


def read(start, count):
    count = min(count, 0x10000 - start)
    if count <= 0 or (start, count) in tried:
        return None
    for _ in range(3):
        t = time.time()
        v, err = c.read(start, count)
        if v is not None:
            for i, x in enumerate(v):
                regs[start + i] = x
            return v
        if err == "exception 11" and time.time() - t > 0.8:
            break                         # the inverter really didn't answer
        time.sleep(6)                     # a paused bus or a dropped connection: wait and retry
    tried.add((start, count))
    return None


def covered(a):
    return a in regs


# 1: the whole space in blocks of 125
for start in range(0, 0x10000, 125):
    if all(covered(a) for a in range(start, min(start + 125, 0x10000))):
        continue
    ok = read(start, 125) is not None
    if start % (125 * 20) == 0 or ok:
        log(f"pass 1 0x{start:04X} {'answered' if ok else '-'}  ({len(regs)} registers so far)")
    if start % (125 * 8) == 0:
        save()
save()

# 2: dead blocks below 0x3000 in 16-register pieces
for start in range(0, 0x3000, 16):
    if not any(covered(a) for a in range(start, start + 16)):
        if read(start, 16) is not None:
            log(f"pass 2 0x{start:04X} answered")
save()
log("pass 2 done")


# 3: edges - wherever a covered register sits next to an uncovered one, extend by binary search
def grow_up(last):
    """Registers after `last` (covered): find the longest run that answers."""
    lo, hi = 0, 16                         # lo answers (0 = nothing), hi assumed not to
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if read(last + 1, mid) is not None:
            lo = mid
        else:
            hi = mid
    return lo


def grow_down(first):
    lo, hi = 0, 16
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if first - mid >= 0 and read(first - mid, mid) is not None:
            lo = mid
        else:
            hi = mid
    return lo


changed = True
while changed:
    changed = False
    for a in sorted(regs):
        if a + 1 < 0x10000 and not covered(a + 1) and grow_up(a):
            changed = True
        if a > 0 and not covered(a - 1) and grow_down(a):
            changed = True
    save()
log(f"done: {len(regs)} registers in {time.time() - started:.0f}s")

"""Check the finished board against the case, and press every key in a simulation of its chips.

Reads the .kicad_pcb file itself, so it checks what gets ordered. Exits 1 on any problem.
"""
import json
import math
import sys

import pcbnew

from design import BOARD, CASE, NAME, POSTS, POST_SIZE, ROOT, SCREWS, STAB, keys

PX, PV, PR = POST_SIZE
board = pcbnew.LoadBoard(f"{ROOT}/{NAME}.kicad_pcb")
bad = []
mm = lambda p: (p.x / 1e6 - 210, 200 - p.y / 1e6)
fps = {f.GetReference(): f for f in board.GetFootprints()}


def need(ok, text):
    if not ok:
        bad.append(text)


# ---- positions ----
def centre_hole(f):
    return mm(max((p for p in f.Pads()), key=lambda p: p.GetDrillSize().x).GetPosition())

for k in keys():
    x, v = centre_hole(fps[f"SW{k['n']}"])
    need(math.hypot(x - k["x"], v - k["v"]) < 0.01, f"key {k['legend']} is off by {x-k['x']:.3f}, {v-k['v']:.3f}")
leds = sorted(CASE["program_leds_5mm"]) + [CASE["power_led_5mm"]]
for i, (lx, lv) in enumerate(leds):
    ps = [mm(p.GetPosition()) for p in fps[f"D{101+i}"].Pads()]
    need(math.hypot(sum(p[0] for p in ps) / 2 - lx, ps[0][1] - lv) < 0.01, f"light {i} is off")
for i, (sx, sv) in enumerate(SCREWS):
    p = list(fps[f"H{i+1}"].Pads())[0]
    x, v = mm(p.GetPosition())
    need(math.hypot(x - sx, v - sv) < 0.01 and abs(p.GetDrillSize().x / 1e6 - 3.4) < 1e-3, f"screw {i+1} is off")
bb = board.GetBoardEdgesBoundingBox()
need(abs(bb.GetWidth() / 1e6 - 289.1) < .02 and abs(bb.GetHeight() / 1e6 - 148.1) < .02, "board size")

# ---- clearance to the case ----
def to_rect(x, v, r):
    x0, v0, x1, v1 = r
    return math.hypot(max(x0 - x, 0, x - x1), max(v0 - v, 0, v - v1))

least = {}
def gap(kind, what, d, want):
    if d < least.get(kind, (9e9,))[0]:
        least[kind] = (d, what)
    need(d >= want, f"{kind}: {what} only {d:.2f} mm")

bodies = {}
for ref, f in fps.items():
    if ref[0] == "H":
        continue
    if ref.startswith("ST"):
        x, v = mm(f.GetPosition())
        s = STAB[float(f.GetFPIDAsString().split("_")[-1][:-1])]
        for sx in (-s, s):
            bodies[f"{ref}{'L' if sx < 0 else 'R'}"] = (x + sx - 3.4, v - 10.6, x + sx + 3.4, v + 9)
        continue
    b = f.GetCourtyard(pcbnew.F_CrtYd).BBox()
    if ref.startswith("SW"):
        x, v = centre_hole(f); bodies[ref] = (x - 7, v - 7, x + 7, v + 7); continue
    m = 0.25
    bodies[ref] = (b.GetLeft() / 1e6 - 210 + m, 200 - b.GetBottom() / 1e6 + m, b.GetRight() / 1e6 - 210 - m, 200 - b.GetTop() / 1e6 - m)
for ref, r in bodies.items():
    for i, (sx, sv) in enumerate(SCREWS):
        gap("part to screw boss (above)", f"{ref} / screw {i+1}", to_rect(sx, sv, r) - 4.0, 0.3)
names = sorted(bodies)
for i, a in enumerate(names):
    for b in names[i + 1:]:
        A, B = bodies[a], bodies[b]
        dx, dv = max(A[0] - B[2], B[0] - A[2]), max(A[1] - B[3], B[1] - A[3])
        need(max(dx, dv) > 0, f"parts overlap: {a} and {b}")
for ref, f in fps.items():
    if ref[0] == "H":
        continue
    for p in f.Pads():
        x, v = mm(p.GetPosition())
        rad = max(p.GetSize().x, p.GetSize().y) / 2e6
        if ref.startswith("ST"):
            rad = 2.6  # screw head or clip foot under the board
        for px, pv in POSTS:
            gap("joint to support post (below)", f"{ref} / post {px},{pv}", to_rect(x, v, (px - PX / 2 + PR, pv - PV / 2 + PR, px + PX / 2 - PR, pv + PV / 2 - PR)) - PR - rad, 0.3)
        for i, (sx, sv) in enumerate(SCREWS):
            gap("joint to screw column (below)", f"{ref} / screw {i+1}", math.hypot(x - sx, v - sv) - 5.0 - rad, 0.3)

# ---- logic: clock the real netlist ----
net = {(r, p.GetNumber()): p.GetNetname().lstrip("/") for r, f in fps.items() for p in f.Pads() if p.GetNumber()}
for (r, n), name in net.items():
    if r[0] == "U" and n == "16":
        need(name == "+3V3", f"{r} supply")
    if r[0] == "U" and n == "8":
        need(name == "GND", f"{r} ground")
OUT = ["15", "1", "2", "3", "4", "5", "6", "7"]   # 74HC595 QA..QH
INP = ["11", "12", "13", "14", "3", "4", "5", "6"]  # 74HC165 D0..D7


class Keyboard:
    """Three 595s and a 165, wired by the board's own nets."""
    def __init__(self):
        self.shift = {u: [0] * 8 for u in ("U1", "U2", "U3")}
        self.latch = {u: [1] * 8 for u in self.shift}
        self.regs, self.down = [0] * 8, set()
        need(all(net[u, "10"] == "+3V3" and net[u, "13"] == "GND" for u in self.shift), "595 clear/enable")
        need(net["U4", "15"] == "GND" and net["U4", "10"] == "GND", "165 clock enable")
        need(len({net[u, "11"] for u in self.shift} | {net["U4", "2"], net["J1", "3"], "SCK"}) == 1, "clock wiring")
        need(len({net[u, "12"] for u in self.shift} | {net["U4", "1"], net["J1", "5"], "LATCH"}) == 1, "latch wiring")
        need({net["R17", "1"], net["R17", "2"]} == {net["U4", "9"], net["J1", "6"]}, "data out wiring")

    def level(self):
        lv = {"+3V3": 1, "GND": 0}
        for u in self.shift:
            for pin, b in zip(OUT, self.latch[u]):
                lv[net[u, pin]] = b
        for r in range(6):  # each row needs its own pull-up
            ups = [x for x in range(10, 16) if f"ROW{r}" in (net[f"R{x}", "1"], net[f"R{x}", "2"]) and "+3V3" in (net[f"R{x}", "1"], net[f"R{x}", "2"])]
            need(len(ups) == 1, f"pull-up on row {r}")
            lv[f"ROW{r}"] = 1
        for n in self.down:  # row -> diode anode (pin 2), cathode (pin 1) -> switch -> column
            if lv[net[f"SW{n}", "1"]] == 0 and net[f"SW{n}", "2"] == net[f"D{n}", "1"]:
                lv[net[f"D{n}", "2"]] = 0
        return lv

    def clock(self, mosi):
        q = self.regs[7]
        src = {net["J1", "4"]: mosi, **{net[u, "9"]: self.shift[u][7] for u in ("U1", "U2")}}
        self.shift = {u: [src[net[u, "14"]]] + s[:7] for u, s in self.shift.items()}
        self.regs = [0] + self.regs[:7]
        return q

    def pulse(self):
        lv = self.level(); self.regs = [lv[net["U4", p]] for p in INP]  # low: load the rows
        self.latch = {u: list(s) for u, s in self.shift.items()}        # high: show new columns

    def transfer(self, word):
        got = 0
        for i in range(23, -1, -1):
            got = got << 1 | self.clock(word >> i & 1)
        self.pulse()
        return got


def scan(kb, lights=0):
    """Read all 14 columns the way firmware does: each transfer returns the column sent two before."""
    word = lambda c: lights << 16 | 0xC000 | (0x3FFF & ~(1 << c % 14))
    got = [kb.transfer(word(i)) >> 16 for i in range(16)][2:]
    need(all(g >> 6 == 0b10 for g in got), "keyboard-present bits")
    return {(r, c) for c in range(14) for r in range(6) if not got[c] >> r & 1}


kb = Keyboard()
ks = keys()
need(scan(kb) == set(), "no key pressed should read as nothing")
for k in ks:
    kb.down = {k["n"]}
    need(scan(kb) == {(k["row"], k["col"])}, f"key {k['legend']} reads as {scan(kb)}")
kb.down = {k["n"] for k in ks}
need(scan(kb) == {(k["row"], k["col"]) for k in ks}, "all 68 keys at once")
for bit in range(8):
    kb.transfer(1 << bit + 16 | 0xFFFF)
    lit = [i for i in range(8) if any(
        dict(zip((net["U3", p] for p in OUT), kb.latch["U3"])).get(net[f"R{i+1}", a]) == 1 and net[f"R{i+1}", b] == net[f"D{101+i}", "2"]
        for a, b in (("1", "2"), ("2", "1"))) and net[f"D{101+i}", "1"] == "GND"]
    need(lit == [7 - bit], f"light bit {bit} lights {lit}")

for kind, (d, what) in least.items():
    print(f"closest {kind}: {d:.2f} mm ({what})")
print("\n".join("PROBLEM " + b for b in bad) or "All positions, clearances, 68 keys and 8 lights check out.")
sys.exit(bool(bad))

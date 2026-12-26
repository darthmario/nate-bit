"""Build the unrouted board from the schematic's netlist and design.py's positions.

Run make_schematic.py first. The routed board in the repo is the one to order;
this writes one without traces, to the file you name.
"""
import os
import re
import subprocess
import sys

import pcbnew
from pcbnew import F_Cu, B_Cu, F_SilkS, B_SilkS, F_Mask, Edge_Cuts, FromMM, VECTOR2I, wxPoint  # noqa

from design import BOARD, NAME, POSTS, ROOT, SCREWS, STAB, parts

FPS = "/usr/share/kicad/footprints"
OUT = sys.argv[1]  # always asked for, so the routed board is not replaced by accident
OX, OY = 210.0, 200.0
pt = lambda x, v: VECTOR2I(FromMM(OX + x), FromMM(OY - v))

net_file = "/tmp/nate-bit-keyboard.net"
subprocess.run(["kicad-cli", "sch", "export", "netlist", "-o", net_file, f"{ROOT}/{NAME}.kicad_sch"], check=True, stdout=subprocess.DEVNULL)
netlist = open(net_file).read()
pin_net = {}
for m in re.finditer(r'\(net \(code "\d+"\) \(name "([^"]*)"\).*?(?=\n    \(net |\Z)', netlist, re.S):
    for ref, pin in re.findall(r'\(ref "([^"]+)"\) \(pin "([^"]+)"', m.group(0)):
        pin_net[ref, pin] = m.group(1)
comp = {}
for m in re.finditer(r'\(comp \(ref "([^"]+)"\)\s+\(value "([^"]*)"\)\s+\(footprint "([^"]*)"\).*?\(tstamps "([^"]+)"\)', netlist, re.S):
    comp[m.group(1)] = m.groups()[1:]

board = pcbnew.BOARD()
ds = board.GetDesignSettings()
ds.SetBoardThickness(FromMM(1.6))
ds.m_TrackMinWidth = FromMM(0.2)
ds.m_MinClearance = FromMM(0.2)
ds.m_CopperEdgeClearance = FromMM(0.5)
ds.m_HoleClearance = FromMM(0.25)
ds.m_HoleToHoleMin = FromMM(0.5)
ds.m_MinThroughDrill = FromMM(0.3)
ds.m_ViasMinSize = FromMM(0.6)
nc = ds.m_NetSettings.m_DefaultNetClass
nc.SetClearance(FromMM(0.25)); nc.SetTrackWidth(FromMM(0.3)); nc.SetViaDiameter(FromMM(0.8)); nc.SetViaDrill(FromMM(0.4))

nets = {}
for name in sorted(set(pin_net.values())):
    n = pcbnew.NETINFO_ITEM(board, name)
    board.Add(n)
    nets[name] = n


def npth(fp, x, y, d):
    p = pcbnew.PAD(fp)
    p.SetAttribute(pcbnew.PAD_ATTRIB_NPTH)
    p.SetShape(pcbnew.PAD_SHAPE_CIRCLE)
    p.SetSize(VECTOR2I(FromMM(d), FromMM(d)))
    p.SetDrillSize(VECTOR2I(FromMM(d), FromMM(d)))
    p.SetLayerSet(p.UnplatedHoleMask())
    p.SetPos0(VECTOR2I(FromMM(x), FromMM(y)))
    p.SetPosition(VECTOR2I(FromMM(x), FromMM(y)))
    fp.Add(p)


def own_footprint(name):
    fp = pcbnew.FOOTPRINT(board)
    fp.SetAttributes(pcbnew.FP_THROUGH_HOLE | (pcbnew.FP_EXCLUDE_FROM_BOM if "Screw" in name else 0))
    if name.startswith("CaseScrew"):
        npth(fp, 0, 0, 3.4)
    else:  # Cherry-style PCB-mount stabilizer: 3.05 mm hole at the back, 4 mm hole at the front
        s = STAB[float(re.search(r"([\d.]+)u", name).group(1))]
        for sx in (-s, s):
            npth(fp, sx, -6.985, 3.05)
            npth(fp, sx, 8.255, 4.0)
            r = pcbnew.FP_SHAPE(fp, pcbnew.SHAPE_T_RECT)
            r.SetStart0(VECTOR2I(FromMM(sx - 3.4), FromMM(-9))); r.SetEnd0(VECTOR2I(FromMM(sx + 3.4), FromMM(10.6)))
            r.SetStart(r.GetStart0()); r.SetEnd(r.GetEnd0())
            r.SetLayer(F_SilkS); r.SetWidth(FromMM(0.12))
            fp.Add(r)
    return fp


def silk(text, x, v, size=1.0, layer=F_SilkS, thick=None, just=None, rot=0):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(text); t.SetPosition(pt(x, v)); t.SetLayer(layer)
    t.SetTextSize(VECTOR2I(FromMM(size), FromMM(size))); t.SetTextThickness(FromMM(thick or size * 0.15))
    t.SetMirrored(layer == B_SilkS)
    if just:
        t.SetHorizJustify(just)
    t.SetTextAngle(pcbnew.EDA_ANGLE(rot, pcbnew.DEGREES_T))
    board.Add(t)


SHOW_REF = {}
for p in parts():
    ref = p["ref"]
    value, fpid, tstamp = comp[ref]
    lib, name = fpid.split(":")
    fp = own_footprint(name) if lib == "NateBit" else pcbnew.FootprintLoad(f"{FPS}/{lib}.pretty", name)
    fp.SetFPID(pcbnew.LIB_ID(lib, name))
    fp.SetReference(ref); fp.SetValue(value)
    fp.SetPath(pcbnew.KIID_PATH("/" + tstamp))
    board.Add(fp)
    fp.SetPosition(VECTOR2I(0, 0))
    fp.SetOrientationDegrees(p["rot"])
    # put the middle of the pads (for switches, the big centre hole) on the wanted spot
    if ref.startswith("SW"):
        mid = VECTOR2I(FromMM(-2.54), FromMM(5.08))
    elif ref.startswith("J1"):
        a, b = fp.FindPadByNumber("1").GetPosition(), fp.FindPadByNumber("6").GetPosition()
        mid = VECTOR2I((a.x + b.x) // 2, a.y)
    else:
        ps = [q.GetPosition() for q in fp.Pads()]
        mid = VECTOR2I((min(q.x for q in ps) + max(q.x for q in ps)) // 2, (min(q.y for q in ps) + max(q.y for q in ps)) // 2)
        if ref.startswith("ST"):
            mid = VECTOR2I(0, 0)
    fp.SetPosition(pt(p["x"], p["v"]) - mid)
    for pad in fp.Pads():
        n = pin_net.get((ref, pad.GetNumber()))
        if n:
            pad.SetNet(nets[n])
    if ref == "J2":
        fp.SetAttributes(fp.GetAttributes() | pcbnew.FP_EXCLUDE_FROM_BOM | pcbnew.FP_EXCLUDE_FROM_POS_FILES)
    fp.Value().SetVisible(False)
    r = fp.Reference()
    r.SetTextSize(VECTOR2I(FromMM(0.8), FromMM(0.8))); r.SetTextThickness(FromMM(0.12))
    r.SetTextAngle(pcbnew.EDA_ANGLE(90 if ref[0] == "C" else 0, pcbnew.DEGREES_T))
    x, v = p["x"], p["v"]
    if ref[0] == "H" or ref.startswith("ST"):
        r.SetVisible(False)
    elif ref.startswith("SW"):
        r.SetPosition(pt(x - 4.2, v - 4.2))
        legend = {"BACKSPACE": "BACK"}.get(p["value"], p["value"])
        silk(legend, x, v - 4.2 if len(legend) < 3 else v - 5.7, 1.4 if len(legend) < 3 else 1.1)
    elif ref.startswith("D") and p["sym"] == "Device:D":
        r.SetPosition(pt(x, v + 5.75) if p["rot"] else pt(x + 6.2, v))
    elif ref[0] == "D":
        r.SetPosition(pt(x + 4.6, v + 1.6))
    elif ref[0] == "R":
        r.SetPosition(pt(x, v))
    elif ref[0] == "C":
        r.SetPosition(pt(x, v))
    elif ref[0] == "U":
        r.SetPosition(pt(x, v + 1.2)); r.SetTextSize(VECTOR2I(FromMM(1.2), FromMM(1.2)))
        silk(value, x, v - 1.4, 1.2)
    elif ref == "J1":
        r.SetPosition(pt(x + 11.2, v + 2)); r.SetVisible(True)
    elif ref == "J2":
        r.SetPosition(pt(x + 8.8, v))

# Outline
B = BOARD
def edge(shape, *pts):
    s = pcbnew.PCB_SHAPE(board, shape); s.SetLayer(Edge_Cuts); s.SetWidth(FromMM(0.1))
    if shape == pcbnew.SHAPE_T_SEGMENT:
        s.SetStart(pt(*pts[0])); s.SetEnd(pt(*pts[1]))
    else:
        s.SetArcGeometry(*[pt(*q) for q in pts])
    board.Add(s)
r = B["r"]; k = r * (1 - 2 ** -0.5)
x0, x1, v0, v1 = B["x0"], B["x1"], B["v0"], B["v1"]
S, A = pcbnew.SHAPE_T_SEGMENT, pcbnew.SHAPE_T_ARC
edge(S, (x0 + r, v0), (x1 - r, v0)); edge(A, (x1 - r, v0), (x1 - k, v0 + k), (x1, v0 + r))
edge(S, (x1, v0 + r), (x1, v1 - r)); edge(A, (x1, v1 - r), (x1 - k, v1 - k), (x1 - r, v1))
edge(S, (x1 - r, v1), (x0 + r, v1)); edge(A, (x0 + r, v1), (x0 + k, v1 - k), (x0, v1 - r))
edge(S, (x0, v1 - r), (x0, v0 + r)); edge(A, (x0, v0 + r), (x0 + k, v0 + k), (x0 + r, v0))


def poly_zone(points, layers, keepout=False, net=None, name=""):
    z = pcbnew.ZONE(board)
    ls = pcbnew.LSET()
    for l in layers:
        ls.AddLayer(l)
    z.SetLayerSet(ls)
    z.AddPolygon(pcbnew.VECTOR_VECTOR2I([pt(*q) for q in points]))
    z.SetZoneName(name)
    if keepout:
        z.SetIsRuleArea(True)
        z.SetDoNotAllowCopperPour(True); z.SetDoNotAllowTracks(True); z.SetDoNotAllowVias(True)
        z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False)
    else:
        z.SetNet(nets[net]); z.SetLocalClearance(FromMM(0.3)); z.SetMinThickness(FromMM(0.25))
        z.SetThermalReliefGap(FromMM(0.4)); z.SetThermalReliefSpokeWidth(FromMM(0.5))
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    board.Add(z)


import math
circle = lambda x, v, r, n=24: [(x + r * math.cos(2 * math.pi * i / n), v + r * math.sin(2 * math.pi * i / n)) for i in range(n)]
clip = lambda ps: [(min(max(a, x0), x1), min(max(b, v0), v1)) for a, b in ps]
for i, (x, v) in enumerate(SCREWS):  # 8 mm boss above, 10 mm column below
    poly_zone(clip(circle(x, v, 5.3)), [F_Cu, B_Cu], True, name=f"case screw {i+1}")
for x, v in POSTS:  # case posts touch the underside here
    poly_zone([(x - 8.2, v - 3.2), (x + 8.2, v - 3.2), (x + 8.2, v + 3.2), (x - 8.2, v + 3.2)], [B_Cu], True, name="case post")
e = 0.6
for l in (F_Cu, B_Cu):
    poly_zone([(x0 + e, v0 + e), (x1 - e, v0 + e), (x1 - e, v1 - e), (x0 + e, v1 - e)], [l], net="GND", name="GND")

# Words
silk("NATE-BIT KEYBOARD", 88, 132.8, 2.2, thick=0.35)
silk("rev A   GPL-3.0   github.com/darthmario/nate-bit", 88, 129.6, 1.0)
for i, t in enumerate(("3V3", "GND", "SCK", "MOSI", "LATCH", "MISO")):
    silk(t, -33 + 6.25 - 2.5 * i, 126.9, 0.8, rot=90, just=pcbnew.GR_TEXT_H_ALIGN_RIGHT)
silk("NATE-BIT KEYBOARD rev A", 88, 132.8, 2.0, B_SilkS)
silk("Trim all leads to 2 mm or less. Parts go on the other side.", 88, 129.2, 1.1, B_SilkS)
silk("LIGHTS: bit 7", -128.5, 116, 1.0)
silk("POWER", 2, 111.9, 1.0)

os.makedirs(f"{ROOT}/NateBit.pretty", exist_ok=True)
for n in ("CaseScrew_3.4mm", "Stabilizer_MX_2.00u", "Stabilizer_MX_2.25u", "Stabilizer_MX_6.25u"):
    f = own_footprint(n)
    f.SetFPID(pcbnew.LIB_ID("NateBit", n)); f.SetReference("REF**"); f.SetValue(n)
    pcbnew.FootprintSave(f"{ROOT}/NateBit.pretty", f)

board.BuildConnectivity()
pcbnew.SaveBoard(OUT, board)
print("saved", OUT, len(board.GetFootprints()), "footprints")

"""Build the switch plate: one FR4 sheet, no copper, with a hole for every switch and stabilizer."""
import pcbnew
from pcbnew import FromMM, VECTOR2I

from design import ROOT, STAB, keys

board = pcbnew.BOARD()
board.GetDesignSettings().SetBoardThickness(FromMM(1.6))
pt = lambda x, v: VECTOR2I(FromMM(210 + x), FromMM(200 - v))


def outline(points):
    for a, b in zip(points, points[1:] + points[:1]):
        s = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_SEGMENT)
        s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(FromMM(0.1)); s.SetStart(pt(*a)); s.SetEnd(pt(*b))
        board.Add(s)


def rect(x0, v0, x1, v1):
    outline([(x0, v0), (x1, v0), (x1, v1), (x0, v1)])


# Main sheet, a neck between two case screws, and the START row
outline([(-143.5, -0.9), (143.5, -0.9), (143.5, 96.1), (126, 96.1), (126, 105.6), (143.5, 105.6), (143.5, 126.7),
         (28, 126.7), (28, 105.6), (62, 105.6), (62, 96.1), (-143.5, 96.1)])
for k in keys():
    x, v = k["x"], k["v"]
    rect(x - 7, v - 7, x + 7, v + 7)
    if k["u"] in STAB:
        for s in (-STAB[k["u"]], STAB[k["u"]]):
            rect(x + s - 3.5, v - 8.6, x + s + 3.5, v + 6.5)
t = pcbnew.PCB_TEXT(board)
t.SetText("NATE-BIT KEYBOARD PLATE rev A   1.6 mm FR4, no copper"); t.SetPosition(pt(94, 100.9)); t.SetLayer(pcbnew.F_SilkS)
t.SetTextSize(VECTOR2I(FromMM(1.2), FromMM(1.2))); t.SetTextThickness(FromMM(0.18))
board.Add(t)
pcbnew.SaveBoard(f"{ROOT}/plate/nate-bit-plate.kicad_pcb", board)

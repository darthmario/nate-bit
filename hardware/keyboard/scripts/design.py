"""The keyboard's parts, connections and positions. Everything else is built from this.

Units are mm: x runs right, v runs toward the back of the case, as in the case design.
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
NAME = "nate-bit-keyboard"
CASE = json.load(open(os.path.join(ROOT, "..", "keycaps", "key-positions.json")))

BOARD = dict(x0=-144.5, x1=144.5, v0=-9.5, v1=138.5, r=3.0)
SCREWS = CASE["case_screws_3.4mm_clearance"]
# Case posts that hold the middle of the board up from below: length, depth, corner radius
POST_SIZE = (14, 5, 2.4)
POSTS = [(x, v) for x in (-99, -33, 33, 99) for v in (38.1, 76.2)]

STAB = {2: 11.938, 2.25: 11.938, 6.25: 50.0}

# Column of every key, row by row, left to right
ROW_V = {85.725: 0, 66.675: 1, 47.625: 2, 28.575: 3, 9.525: 4, 116.025: 5}
ROW_COLS = {
    0: list(range(14)),
    1: list(range(14)),
    2: list(range(12)) + [13],
    3: list(range(14)),
    4: [0, 1, 2, 6, 9, 10, 11, 12, 13],
    5: [9, 10, 12, 13],
}
NICE = {"SHF": "SHIFT", "BACK": "BACKSPACE", "BRK": "BREAK", "<": "LEFT", ">": "RIGHT", "^": "UP", "v": "DOWN"}


def keys():
    """All 68 keys in reading order, with their place in the matrix."""
    rows = {}
    for k in CASE["keys"]:
        rows.setdefault(ROW_V[k["v"]], []).append(k)
    out = []
    for r in range(6):
        ks = sorted(rows[r], key=lambda k: k["x"])
        assert len(ks) == len(ROW_COLS[r])
        for k, c in zip(ks, ROW_COLS[r]):
            n = len(out) + 1
            out.append(dict(n=n, legend=NICE.get(k["legend"], k["legend"]), x=k["x"], v=k["v"],
                            u=k["width_u"], row=r, col=c))
    assert len(out) == 68 and len({(k["row"], k["col"]) for k in out}) == 68
    return out


FP = dict(
    diode="Diode_THT:D_DO-35_SOD27_P7.62mm_Horizontal",
    led="LED_THT:LED_D5.0mm",
    r="Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P10.16mm_Horizontal",
    c="Capacitor_THT:C_Disc_D5.0mm_W2.5mm_P5.00mm",
    dip="Package_DIP:DIP-16_W7.62mm",
    jst="Connector_JST:JST_XH_S6B-XH-A_1x06_P2.50mm_Horizontal",
    hdr="Connector_PinHeader_2.54mm:PinHeader_1x06_P2.54mm_Vertical",
    hole="NateBit:CaseScrew_3.4mm",
)


def parts():
    """Every part: ref, symbol, value, footprint, pin->net, centre x/v, turn (degrees)."""
    P = []

    def add(ref, sym, value, fp, nets, x, v, rot=0, **kw):
        P.append(dict(ref=ref, sym=sym, value=value, fp=fp, nets=nets, x=x, v=v, rot=rot, **kw))

    for k in keys():
        n, x, v = k["n"], k["x"], k["v"]
        sw = f"KEY{n}"
        # KiCad's wide-key footprints carry stabilizer holes; here those are parts of their own
        fpname = "1.00u" if k["u"] in STAB else f"{k['u']:.2f}u"
        add(f"SW{n}", "Switch:SW_Push", k["legend"], f"Button_Switch_Keyboard:SW_Cherry_MX_{fpname}_PCB",
            {"1": f"COL{k['col']}", "2": sw}, x, v, key=k)
        # The diode stands in the 5 mm gap to the right of the switch. Keys with a
        # stabilizer, and the last key of a row at the board's edge, use the gap in front.
        nets = {"1": sw, "2": f"ROW{k['row']}"}
        if k["u"] in STAB or x > 130:
            back = k["u"] == 6.25  # the space bar has a case screw in front of it
            dx = -1.35 if x > 130 else 0
            add(f"D{n}", "Device:D", "1N4148", FP["diode"], nets, x + dx, v + (9.525 if back else -9.525), 0)
        else:
            add(f"D{n}", "Device:D", "1N4148", FP["diode"], nets, x + 9.525, v, 90)
    st = 0
    for k in keys():
        if k["u"] in STAB:
            st += 1
            add(f"ST{st}", "Mechanical:MountingHole", f"Stabilizer {k['u']:g}u", f"NateBit:Stabilizer_MX_{k['u']:.2f}u",
                {}, k["x"], k["v"])

    # Program lights: bit 7 is the leftmost light, so a byte reads left to right
    for i, (x, v) in enumerate(sorted(CASE["program_leds_5mm"])):
        bit = 7 - i
        add(f"D{101+i}", "Device:LED", f"Red 5mm (bit {bit})", FP["led"], {"1": "GND", "2": f"LEDA{bit}"}, x, v)
        add(f"R{1+i}", "Device:R", "330", FP["r"], {"1": f"LED{bit}", "2": f"LEDA{bit}"}, x, v + 5.9)
    x, v = CASE["power_led_5mm"]
    add("D109", "Device:LED", "Red 5mm (power)", FP["led"], {"1": "GND", "2": "PWRA"}, x, v)
    add("R9", "Device:R", "330", FP["r"], {"1": "+3V3", "2": "PWRA"}, x, v + 5.9)

    hc595 = lambda q, ser, out: {**{p: n for p, n in zip(["15", "1", "2", "3", "4", "5", "6", "7"], q)},
                                 "14": ser, "9": out, "11": "SCK", "12": "LATCH", "13": "GND", "10": "+3V3",
                                 "16": "+3V3", "8": "GND"}
    add("U1", "74xx:74HC595", "74HC595", FP["dip"], hc595([f"COL{i}" for i in range(8)], "MOSI", "CHAIN1"), -88, 105.2, 90)
    add("U2", "74xx:74HC595", "74HC595", FP["dip"],
        hc595([f"COL{i}" for i in range(8, 14)] + [None, None], "CHAIN1", "CHAIN2"), -30, 105.2, 90)
    add("U3", "74xx:74HC595", "74HC595", FP["dip"], hc595([f"LED{i}" for i in range(8)], "CHAIN2", None), -90, 131.6, 270)
    # Row readings. D7 high and D6 low come out first, so the computer can tell a keyboard is there.
    add("U4", "74xx:74HC165", "74HC165", FP["dip"],
        {"1": "LATCH", "2": "SCK", "15": "GND", "10": "GND", "16": "+3V3", "8": "GND", "7": None, "9": "QROW",
         "11": "ROW0", "12": "ROW1", "13": "ROW2", "14": "ROW3", "3": "ROW4", "4": "ROW5", "5": "GND", "6": "+3V3"},
        8, 105.2, 270)
    # Clear of the bosses, next to each chip's power pins
    for ref, value, cx, cv, rot in (("C1", "100nF", -107, 105.2, 90), ("C2", "100nF", -48.5, 108.5, 90),
                                    ("C3", "100nF", -71, 131.6, 90), ("C4", "100nF", -10.5, 105.2, 90),
                                    ("C5", "10uF", -18.8, 131.5, 90)):
        add(ref, "Device:C", value, FP["c"], {"1": "+3V3", "2": "GND"}, cx, cv, rot)
    spots = [(cx, cv) for cv in (126.6, 129.8, 133.0) for cx in (-8, 6, 20)]
    names = [("R10", "10k", {"1": "+3V3", "2": "ROW0"}), ("R11", "10k", {"1": "+3V3", "2": "ROW1"}),
             ("R12", "10k", {"1": "+3V3", "2": "ROW2"}), ("R13", "10k", {"1": "+3V3", "2": "ROW3"}),
             ("R14", "10k", {"1": "+3V3", "2": "ROW4"}), ("R15", "10k", {"1": "+3V3", "2": "ROW5"}),
             ("R16", "10k", {"1": "+3V3", "2": "LATCH"}), ("R17", "100", {"1": "QROW", "2": "MISO"})]
    for (ref, val, nets), (cx, cv) in zip(names, spots):
        add(ref, "Device:R", val, FP["r"], nets, cx, cv)
    link = {"1": "+3V3", "2": "GND", "3": "SCK", "4": "MOSI", "5": "LATCH", "6": "MISO"}
    add("J1", "Connector_Generic:Conn_01x06", "To main board (JST XH)", FP["jst"], link, -33, 129.3, 180)
    add("J2", "Connector_Generic:Conn_01x06", "Test header (optional)", FP["hdr"], link, 9, 136.4, 90)
    for i, (x, v) in enumerate(SCREWS):
        add(f"H{i+1}", "Mechanical:MountingHole", "Case screw", FP["hole"], {}, x, v)
    return P

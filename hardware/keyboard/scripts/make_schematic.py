"""Write the KiCad schematic from design.py. Run with python3."""
import os
import re
import uuid

from design import NAME, ROOT, parts

SYMS = "/usr/share/kicad/symbols"
NS = uuid.UUID("6e617465-6269-742d-6b65-79626f617264")
uid = lambda s: str(uuid.uuid5(NS, s))


def block(text, start):
    depth, quoted = 0, False
    for j in range(start, len(text)):
        c = text[j]
        if c == '"' and text[j - 1] != "\\":
            quoted = not quoted
        elif not quoted:
            depth += (c == "(") - (c == ")")
            if depth == 0:
                return text[start:j + 1]


def load(libid):
    lib, name = libid.split(":")
    text = open(f"{SYMS}/{lib}.kicad_sym").read()
    b = block(text, text.index(f'(symbol "{name}"'))
    m = re.match(r'\(symbol "[^"]+" \(extends "([^"]+)"\)', b)
    if m:  # flatten a derived symbol onto its parent
        base = m.group(1)
        b2 = block(text, text.index(f'(symbol "{base}"')).replace(f'"{base}', f'"{name}')
        for p in ("Value", "Datasheet", "ki_description"):
            new = re.search(rf'\(property "{p}" "[^"]*"', b)
            if new:
                b2 = re.sub(rf'\(property "{p}" "[^"]*"', lambda _: new.group(0), b2)
        b = b2
    b = b.replace(f'(symbol "{name}"', f'(symbol "{libid}"', 1)
    pins = {}
    for m in re.finditer(r"\(pin \w+ \w+", b):
        p = block(b, m.start())
        x, y, a = re.search(r"\(at ([-\d.]+) ([-\d.]+) ([-\d.]+)\)", p).groups()
        pins[re.search(r'\(number "([^"]+)"', p).group(1)] = (float(x), float(y), int(float(a)))
    return b, pins


libs, body = {}, []


def text_label(net, x, y, ang):
    # ang is the pin's own direction; the label points away from the symbol
    rot, just = {0: (180, "right"), 180: (0, "left"), 90: (270, "right"), 270: (90, "left")}[ang]
    body.append(f'(global_label "{net}" (shape passive) (at {x:.2f} {y:.2f} {rot}) (effects (font (size 1.27 1.27)) (justify {just})) '
                f'(uuid {uid(f"{net}{x}{y}")}) (property "Intersheetrefs" "" (at {x:.2f} {y:.2f} 0) (effects (font (size 1.27 1.27)) hide)))')


def place(p, x, y, extra_props=""):
    b, pins = libs.setdefault(p["sym"], load(p["sym"]))
    u = uid(p["ref"])
    dnp = "yes" if p["ref"] in ("J2",) else "no"
    bom = "no" if p["ref"].startswith("H") else "yes"
    big = p["ref"][0] in "UJ"
    top = max([q[1] for q in pins.values()], default=2.54)
    ry, vy = (y - top - 5, y - top - 2.6) if big else (y - 4.4, y + 4.0)
    rx = x
    if p["ref"].startswith("SW"):
        ry, vy = y - 6.4, y - 4.0
    elif p["ref"][0] == "U":
        rx, ry, vy = x - 7.6, y - top - 2.6, y - top - 0.2
    elif p["ref"][0] in "RC":
        rx, ry, vy = x + 5, y - 1.3, y + 1.3
    body.append(
        f'(symbol (lib_id "{p["sym"]}") (at {x:.2f} {y:.2f} 0) (unit 1) (in_bom {bom}) (on_board yes) (dnp {dnp}) (uuid {u})\n'
        f' (property "Reference" "{p["ref"]}" (at {rx:.2f} {ry:.2f} 0) (effects (font (size 1.27 1.27))))\n'
        f' (property "Value" "{p["value"]}" (at {rx:.2f} {vy:.2f} 0) (effects (font (size 1.27 1.27))))\n'
        f' (property "Footprint" "{p["fp"]}" (at {x:.2f} {y:.2f} 0) (effects (font (size 1.27 1.27)) hide))\n'
        + "".join(f' (pin "{n}" (uuid {uid(p["ref"] + "." + n)}))\n' for n in pins)
        + f' (instances (project "{NAME}" (path "/{uid("root")}" (reference "{p["ref"]}") (unit 1)))))')
    return {n: (x + a, y - c, d) for n, (a, c, d) in pins.items()}


def note(t, x, y, size=2.5):
    body.append(f'(text "{t}" (at {x:.2f} {y:.2f} 0) (effects (font (size {size} {size})) (justify left)) (uuid {uid(t)}))')


def wire(a, b):
    body.append(f'(wire (pts (xy {a[0]:.2f} {a[1]:.2f}) (xy {b[0]:.2f} {b[1]:.2f})) (stroke (width 0) (type default)) (uuid {uid(str(a)+str(b))}))')


G = 2.54
P = {p["ref"]: p for p in parts()}
done = set()


def generic(ref, x, y):
    p = P[ref]
    done.add(ref)
    for n, (px, py, a) in place(p, round(x / G) * G, round(y / G) * G).items():
        net = p["nets"].get(n)
        if net:
            text_label(net, px, py, a)
        elif p["nets"]:
            body.append(f"(no_connect (at {px:.2f} {py:.2f}) (uuid {uid(ref + n + 'nc')}))")


note("Key matrix: a pressed key pulls its row low when its column is driven low. The diodes let any number of keys be held at once.", 15, 18)
for n in range(1, 69):
    sw, d = P[f"SW{n}"], P[f"D{n}"]
    k = sw["key"]
    x, y = (12 + k["col"] * 15) * G, (13 + k["row"] * 11) * G
    a = place(sw, x, y)
    b = place(d, x + 5 * G, y)          # cathode faces the switch
    done.update((sw["ref"], d["ref"]))
    text_label(sw["nets"]["1"], *a["1"])
    if abs(a["2"][0] - b["1"][0]) > 0.01:
        wire(a["2"][:2], b["1"][:2])
    body.append(f'(label "{sw["nets"]["2"]}" (at {b["1"][0]:.2f} {b["1"][1]:.2f} 270) (effects (font (size 0.8 0.8)) (justify right)) (uuid {uid("l"+sw["ref"])}))')
    text_label(d["nets"]["2"], *b["2"])

note("Column drivers", 25, 205); generic("U1", 50, 232); generic("U2", 115, 232)
note("Lights driver", 155, 205); generic("U3", 180, 232)
note("Row reader (D7 high, D6 low: keyboard present)", 225, 198); generic("U4", 250, 232)
note("To the main board", 335, 205); generic("J1", 350, 225); generic("J2", 350, 255)
for i in range(5):
    generic(f"C{i+1}", 390 + i * 18, 225)
for i in range(8):
    generic(f"R{i+1}", 30 + i * 32, 275); generic(f"D{101+i}", 30 + i * 32, 292)
generic("R9", 286, 275); generic("D109", 286, 292)
for i in range(8):
    generic(f"R{i+10}", 30 + i * 32, 320)
note("Holes for stabilizers and case screws", 350, 280)
for i, r in enumerate([r for r in P if r[:2] == "ST" or r[0] == "H"]):
    generic(r, 355 + (i % 10) * 20, 292 + (i // 10) * 13)
assert done == set(P), set(P) - done

for i, net in enumerate(("+3V3", "GND")):  # power comes in on the connector
    b, pins = libs.setdefault("power:PWR_FLAG", load("power:PWR_FLAG"))
    x, y = round((390 + i * 25) / G) * G, round(255 / G) * G
    body.append(f'(symbol (lib_id "power:PWR_FLAG") (at {x:.2f} {y:.2f} 0) (unit 1) (in_bom yes) (on_board yes) (dnp no) (uuid {uid("flag"+net)})\n'
                f' (property "Reference" "#FLG0{i+1}" (at {x:.2f} {y:.2f} 0) (effects (font (size 1.27 1.27)) hide))\n'
                f' (property "Value" "PWR_FLAG" (at {x:.2f} {y-4:.2f} 0) (effects (font (size 1.27 1.27))))\n'
                f' (property "Footprint" "" (at {x:.2f} {y:.2f} 0) (effects (font (size 1.27 1.27)) hide))\n (pin "1" (uuid {uid("flagp"+net)}))\n'
                f' (instances (project "{NAME}" (path "/{uid("root")}" (reference "#FLG0{i+1}") (unit 1)))))')
    text_label(net, x, y, 90)

with open(f"{ROOT}/{NAME}.kicad_sch", "w") as f:
    f.write(f'(kicad_sch (version 20230121) (generator eeschema)\n(uuid {uid("root")})\n(paper "A2")\n'
            '(title_block (title "Nate-bit keyboard") (rev "A") (company "github.com/darthmario/nate-bit") (comment 1 "GPL-3.0"))\n(lib_symbols\n'
            + "\n".join(b for b, _ in libs.values()) + "\n)\n" + "\n".join(body)
            + '\n(sheet_instances (path "/" (page "1")))\n)\n')

"""Write everything a board maker or builder needs from the finished boards."""
import collections
import csv
import os
import subprocess
import zipfile

from design import NAME, ROOT, keys, parts


def run(*a):
    subprocess.run(a, check=True, stdout=subprocess.DEVNULL)


def fab(pcb, out, layers):
    tmp = f"/tmp/fab-{os.path.basename(out)}"
    subprocess.run(["rm", "-rf", tmp]); os.makedirs(tmp)
    run("kicad-cli", "pcb", "export", "gerbers", pcb, "-o", tmp + "/", "-l", layers, "--subtract-soldermask")
    run("kicad-cli", "pcb", "export", "drill", pcb, "-o", tmp + "/", "--excellon-separate-th")
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(tmp)):
            if not f.endswith(".gbrjob"):
                z.write(f"{tmp}/{f}", f)


os.makedirs(f"{ROOT}/order", exist_ok=True)
fab(f"{ROOT}/{NAME}.kicad_pcb", f"{ROOT}/order/{NAME}-rev-a.zip",
    "F.Cu,B.Cu,F.Mask,B.Mask,F.Silkscreen,B.Silkscreen,Edge.Cuts")
fab(f"{ROOT}/plate/nate-bit-plate.kicad_pcb", f"{ROOT}/order/nate-bit-plate-rev-a.zip",
    "F.Cu,B.Cu,F.Mask,B.Mask,F.Silkscreen,B.Silkscreen,Edge.Cuts")
run("kicad-cli", "sch", "export", "pdf", "-o", f"{ROOT}/schematic.pdf", f"{ROOT}/{NAME}.kicad_sch")

WHAT = {
    "SW": ("MX-style switch, light linear, 5-pin (PCB mount)", "any brand"),
    "D": ("Diode 1N4148, DO-35, through-hole", "1N4148"),
    "L": ("LED, red, 5 mm, with a 5 mm tall spacer", "any brand"),
    "330": ("Resistor 330 ohm, 1/4 W, 6.3 mm body", ""), "10k": ("Resistor 10k, 1/4 W, 6.3 mm body", ""),
    "100": ("Resistor 100 ohm, 1/4 W, 6.3 mm body", ""),
    "100nF": ("Ceramic capacitor 100 nF, 5 mm lead spacing", ""),
    "10uF": ("Ceramic capacitor 10 uF, 10 V or more, 5 mm lead spacing, under 8 mm tall", ""),
    "74HC595": ("Shift register, DIP-16 (HC, not HCT or LS)", "SN74HC595N"),
    "74HC165": ("Shift register, DIP-16 (HC, not HCT or LS)", "SN74HC165N"),
    "J1": ("JST XH 6-pin side-entry header, 2.5 mm", "S6B-XH-A"),
    "2u": ("Screw-in PCB-mount stabilizer, 2u (SHIFT, ENTER, BACKSPACE)", "Cherry-style"),
    "6.25u": ("Screw-in PCB-mount stabilizer, 6.25u (space bar)", "Cherry-style"),
}
groups = collections.OrderedDict()
for p in parts():
    r = p["ref"]
    if r[0] == "H" or r == "J2":
        continue
    key = ("SW" if r[:2] == "SW" else "L" if p["sym"] == "Device:LED" else "D" if r[0] == "D" else "J1" if r == "J1"
           else ("6.25u" if "6.25" in p["value"] else "2u") if r[:2] == "ST" else p["value"])
    groups.setdefault(key, []).append(r)
with open(f"{ROOT}/order/parts.csv", "w", newline="") as f:
    w = csv.writer(f, lineterminator="\n"); w.writerow(["Quantity", "Part", "Part number", "Goes at"])
    for k, refs in groups.items():
        w.writerow([len(refs), *WHAT[k], " ".join(refs)])
with open(f"{ROOT}/matrix.csv", "w", newline="") as f:
    w = csv.writer(f, lineterminator="\n"); w.writerow(["switch", "key", "row", "column"])
    for k in keys():
        w.writerow([f"SW{k['n']}", k["legend"], k["row"], k["col"]])

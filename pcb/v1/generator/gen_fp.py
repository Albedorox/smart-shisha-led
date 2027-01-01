#!/usr/bin/env python3
"""Erzeugt die drei eigenen Footprints (Funkmodul, USB-C-Buchse, Lötreihe) und das 3D-Modell des Funkmoduls.

Aufruf: KICAD_FP=/pfad/zu/footprints python3 gen_fp.py <Ausgabeordner>   (3D-Modell nur, wenn cadquery installiert ist)

ESP32-C3-MINI-1: Landeflächen wie im Espressif-Datenblatt (identisch mit ESP32-C6-MINI-1 aus der KiCad-Bibliothek).
USB-C:           KiCad-Footprint, nur der Bestückungsdruck ist an der Platinenkante gekürzt.
"""
import os
import re
import sys

from kisym import block

FP = os.environ.get("KICAD_FP", "/usr/share/kicad/footprints")


def read(lib, name):
    t = open(f"{FP}/{lib}.pretty/{name}.kicad_mod", encoding="utf-8").read()
    return re.sub(r'\s*\(uuid "[^"]*"\)', "", t)


def children(t):
    """Direkte Kindelemente des Footprints."""
    i, out = t.index("\n") + 1, []
    while True:
        m = re.compile(r"\s*\(").match(t, i)
        if not m:
            return out
        b = block(t, m.end() - 1)
        out.append(b)
        i = m.end() - 1 + len(b)


def build(name, parts):
    return f'(footprint "{name}"\n' + "\n".join("\t" + p for p in parts) + "\n)\n"


def line(layer, w, *pts):
    return [f'(fp_line (start {a[0]:g} {a[1]:g}) (end {b[0]:g} {b[1]:g}) (stroke (width {w}) (type solid)) (layer "{layer}"))' for a, b in zip(pts, pts[1:])]


def prop(name, value, x, y, layer, size=0.8):
    return f'(property "{name}" "{value}" (at {x:g} {y:g} 0) (layer "{layer}") (effects (font (size {size} {size}) (thickness 0.13))))'


HEAD = ['(version 20260206)', '(generator "shishaled")', '(layer "F.Cu")']


def esp():
    src = children(read("RF_Module", "ESP32-C6-MINI-1"))
    pads = [c for c in src if c.startswith("(pad")]
    nums = {re.match(r'\(pad "(\d+)"', p).group(1) for p in pads}
    assert nums == {str(i) for i in range(1, 54)}, nums
    p = HEAD + ['(descr "ESP32-C3-MINI-1, Funkmodul mit PCB-Antenne, 16,6 x 13,2 mm. Antenne muss ueber die Platinenkante ragen.")', '(tags "ESP32-C3 WLAN")',
                prop("Reference", "REF**", 0, 6.9, "F.SilkS"), prop("Value", "ESP32-C3-MINI-1", 0, 0, "F.Fab"), "(attr smd)"]
    e = 6.75
    p += line("F.SilkS", 0.12, (-e, -5.4), (-e, -4.6)) + line("F.SilkS", 0.12, (e, -5.4), (e, -4.6))
    p += line("F.SilkS", 0.12, (-e, 5.2), (-e, 5.75), (-5.5, 5.75)) + line("F.SilkS", 0.12, (e, 5.2), (e, 5.75), (5.5, 5.75))
    p += ['(fp_poly (pts (xy -6.95 -4.75) (xy -7.45 -4.45) (xy -7.45 -5.05)) (stroke (width 0.1) (type solid)) (fill yes) (layer "F.SilkS"))']
    p += line("F.CrtYd", 0.05, (-6.85, -11.25), (6.85, -11.25), (6.85, 5.85), (-6.85, 5.85), (-6.85, -11.25))
    p += line("F.Fab", 0.1, (-6.6, -11), (6.6, -11), (6.6, 5.6), (-5.6, 5.6), (-6.6, 4.6), (-6.6, -11)) + line("F.Fab", 0.1, (-6.6, -5.6), (6.6, -5.6))
    p += pads
    layers = '(layers "F.Cu" "B.Cu" "In1.Cu" "In2.Cu")'
    p += [f'(zone (net 0) (net_name "") {layers} (name "Antenne") (hatch edge 0.5) (connect_pads (clearance 0)) (min_thickness 0.25) '
          '(keepout (tracks not_allowed) (vias not_allowed) (pads not_allowed) (copperpour not_allowed) (footprints allowed)) '
          '(fill (thermal_gap 0.5) (thermal_bridge_width 0.5)) (polygon (pts (xy -6.6 -5.55) (xy 6.6 -5.55) (xy 6.6 -11) (xy -6.6 -11))))',
          '(model "${KIPRJMOD}/lib/3d/ESP32-C3-MINI-1.step" (offset (xyz 0 0 0)) (scale (xyz 1 1 1)) (rotate (xyz 0 0 0)))']
    return build("ESP32-C3-MINI-1", p)


def usb():
    out = HEAD + []
    for c in children(read("Connector_USB", "USB_C_Receptacle_HRO_TYPE-C-31-M-12")):
        if c.startswith("(pad") or c.startswith(("(descr", "(tags", "(attr")):
            out.append(c)
        elif '"F.CrtYd"' in c:
            out.append(c.replace("5.32", "5.02"))   # Schraubenkoepfe neben der Buchse
        elif '"F.Fab"' in c and c.startswith("(fp_line"):
            out.append(c)
    out += [prop("Reference", "REF**", 0, -5.645, "F.SilkS"), prop("Value", "USB-C", 0, 0, "F.Fab")]
    out += line("F.SilkS", 0.12, (-4.9, -1.85), (-4.9, 0.05)) + line("F.SilkS", 0.12, (4.9, -1.85), (4.9, 0.05))
    out += ['(model "${KIPRJMOD}/lib/3d/USB_C_HRO_TYPE-C-31-M-12.step" (offset (xyz 0 0 0)) (scale (xyz 1 1 1)) (rotate (xyz 0 0 0)))']
    return build("USB_C_HRO_TYPE-C-31-M-12", out)


def header():
    out = HEAD + ['(descr "Loetreihe 7 x 2,54 mm fuer Zusaetze")', prop("Reference", "REF**", 0, -2.4, "F.SilkS"), prop("Value", "Erweiterung", 0, 17.7, "F.Fab"),
                  "(attr through_hole)"]
    for i in range(7):
        out.append(f'(pad "{i + 1}" thru_hole {"rect" if i == 0 else "circle"} (at 0 {2.54 * i:g}) (size 1.7 1.7) (drill 1) (layers "*.Cu" "*.Mask"))')
    out += line("F.CrtYd", 0.05, (-1.1, -1.1), (1.1, -1.1), (1.1, 16.34), (-1.1, 16.34), (-1.1, -1.1))
    return build("Loetreihe_1x07_P2.54mm", out)


def esp_step(path):
    """Vereinfachtes 3D-Modell: Modulplatine 0,8 mm, Abschirmblech, Antennenzug. Gesamthöhe 2,4 mm laut Datenblatt."""
    try:
        import cadquery as cq
    except ImportError:
        print("cadquery fehlt: 3D-Modell nicht neu erzeugt")
        return
    pcb = cq.Workplane("XY").box(13.2, 16.6, 0.8, centered=(True, False, False)).translate((0, -5.6, 0))
    can = cq.Workplane("XY").box(12.0, 10.4, 1.6, centered=(True, False, False)).edges("|Z").fillet(0.5).edges(">Z").fillet(0.15).translate((0, -5.2, 0.8))
    w, t = 0.5, 0.04
    ant = None
    xs = [-5.6 + 1.6 * i for i in range(8)]
    for i, x in enumerate(xs):
        b = cq.Workplane("XY").box(w, 4.0, t, centered=(True, False, False)).translate((x, 6.4, 0.8))
        ant = b if ant is None else ant.union(b)
        if i:
            ant = ant.union(cq.Workplane("XY").box(1.6 + w, w, t, centered=(True, False, False)).translate((x - 0.8, 9.9 if i % 2 else 6.4, 0.8)))
    a = cq.Assembly(name="ESP32-C3-MINI-1")
    a.add(pcb, name="Platine", color=cq.Color(0.06, 0.07, 0.08))
    a.add(can, name="Blech", color=cq.Color(0.78, 0.78, 0.80))
    a.add(ant, name="Antenne", color=cq.Color(0.80, 0.62, 0.25))
    a.export(path)


def usb_step(path):
    """Vereinfachte USB-C-Buchse (8,94 x 7,3 x 3,26 mm), Oeffnung zur Platinenkante."""
    try:
        import cadquery as cq
    except ImportError:
        return
    body = cq.Workplane("XZ").rect(8.94, 3.26).extrude(7.3).edges("|Y").fillet(1.25).translate((0, 3.65, 1.63))
    hole = cq.Workplane("XZ").rect(8.34, 2.56).extrude(6.2).edges("|Y").fillet(1.2).translate((0, 2.55, 1.63))
    tongue = cq.Workplane("XY").box(6.7, 5.2, 0.7).translate((0, -0.05, 1.63))
    a = cq.Assembly(name="USB-C")
    a.add(body.cut(hole), name="Gehaeuse", color=cq.Color(0.80, 0.80, 0.82))
    a.add(tongue, name="Zunge", color=cq.Color(0.08, 0.08, 0.08))
    a.export(path)


def jst_step(path):
    """Vereinfachte Ringbuchse JST S3B-PH-SM4-TB (Umriss aus dem Footprint, Höhe 5,5 mm)."""
    try:
        import cadquery as cq
    except ImportError:
        return
    body = cq.Workplane("XY").box(9.9, 7.6, 5.5, centered=(True, True, False)).translate((0, -0.6, 0))
    hole = cq.Workplane("XY").box(7.9, 6.2, 3.9).translate((0, -2.3, 2.75))
    pins = None
    for x in (-2, 0, 2):
        q = cq.Workplane("XY").box(0.5, 6.0, 0.5).translate((x, -0.4, 2.6)).union(cq.Workplane("XY").box(0.5, 1.6, 0.25, centered=(True, True, False)).translate((x, 3.8, 0)))
        pins = q if pins is None else pins.union(q)
    a = cq.Assembly(name="JST-PH")
    a.add(body.cut(hole), name="Gehaeuse", color=cq.Color(0.93, 0.90, 0.82))
    a.add(pins, name="Kontakte", color=cq.Color(0.80, 0.80, 0.82))
    a.export(path)


if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(f"{out}/lib/ShishaLed.pretty", exist_ok=True)
    os.makedirs(f"{out}/lib/3d", exist_ok=True)
    for name, text in (("ESP32-C3-MINI-1", esp()), ("USB_C_HRO_TYPE-C-31-M-12", usb()), ("Loetreihe_1x07_P2.54mm", header())):
        open(f"{out}/lib/ShishaLed.pretty/{name}.kicad_mod", "w", encoding="utf-8").write(text)
    esp_step(f"{out}/lib/3d/ESP32-C3-MINI-1.step")
    usb_step(f"{out}/lib/3d/USB_C_HRO_TYPE-C-31-M-12.step")
    jst_step(f"{out}/lib/3d/JST_S3B-PH-SM4-TB.step")
    print("Footprints geschrieben")

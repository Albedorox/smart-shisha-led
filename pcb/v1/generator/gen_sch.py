#!/usr/bin/env python3
"""Erzeugt den Schaltplan (ShishaLed_Mainboard.kicad_sch), die Projektbibliotheken und prueft Pins gegen design.py.

Aufruf: KICAD_SYM=/pfad/zu/symbols python3 gen_sch.py <Ausgabeordner>
"""
import re
import sys
import uuid

import kisym
from design import DNP, HOLES, NO_BOM, PARTS, T

PROJECT = "ShishaLed_Mainboard"
NS = uuid.UUID("6f1d1c0e-51a7-4c3f-9d3a-5b1e5a0f2b01")
ROOT = str(uuid.uuid5(NS, "root"))
FX = "(effects (font (size 1.27 1.27)){})"


def uid(*k):
    return str(uuid.uuid5(NS, "/".join(map(str, k))))


class Sch:
    def __init__(self):
        self.items, self.libs, self.wires, self.labels, self.pins, self.n = [], {}, [], [], {}, 0
        self.anchor = []   # Punkte mit Pin/Label (für Knotenpunkte)

    def lib(self, lib_id):
        if lib_id not in self.libs:
            lib, name = lib_id.split(":")
            self.libs[lib_id] = kisym.CUSTOM[name] if lib == "ShishaLed" else kisym.read_symbol(lib, name)
        return self.libs[lib_id]

    @staticmethod
    def tr(px, py, x, y, rot):
        dx, dy = {0: (px, -py), 90: (-py, -px), 180: (-px, py), 270: (py, px)}[rot]
        return round(x + dx, 3), round(y + dy, 3)

    def part(self, ref, x, y, rot=0, rp=None, vp=None, value=None, footprint=None, lib_id=None, just="left"):
        """Bauteil setzen. rp/vp: Versatz von Referenz und Wert."""
        if ref in PARTS:
            typ, nets, desc = PARTS[ref]
            lib_id0, val, fp, lcsc, mpn, mfr = T[typ]
            lib_id = lib_id or lib_id0
            if typ == "TP":
                val = desc
        else:
            nets, desc, val, fp, lcsc, mpn, mfr = {}, "Befestigung", value or "", footprint or "", "", "", ""
        sym = self.lib(lib_id)
        pins = {n: self.tr(px, py, x, y, rot) for n, (px, py) in kisym.pins_of(sym).items()}
        vertical = len(pins) == 2 and abs(pins[list(pins)[0]][0] - pins[list(pins)[1]][0]) < 0.1
        if rp is None:
            rp = (2.54, -1.27) if vertical else (0, -2.54)
        if vp is None:
            vp = (2.54, 1.27) if vertical else (0, 2.54)
        if vertical and rot == 90:
            just = "right"   # bei 90 Grad spiegelt KiCad die Ausrichtung
        j = f" (justify {just})"
        u = uid("sym", ref)
        bom = "no" if ref in NO_BOM else "yes"
        f = [f'(symbol (lib_id "{lib_id}") (at {x:g} {y:g} {rot}) (unit 1) (body_style 1) (exclude_from_sim no) (in_bom {bom}) (on_board yes) '
             f'(in_pos_files yes) (dnp {"yes" if ref in DNP else "no"}) (uuid "{u}")']
        a = 90 if rot in (90, 270) else 0
        for name, v, (ox, oy), hide in [("Reference", ref, rp, False), ("Value", val, vp, False), ("Footprint", fp, (0, 0), True),
                                        ("Datasheet", "", (0, 0), True), ("Description", desc, (0, 0), True), ("LCSC", lcsc, (0, 0), True),
                                        ("MPN", mpn, (0, 0), True), ("Hersteller", mfr, (0, 0), True)]:
            h = " (hide yes)" if hide else ""
            jj = j if not hide else ""
            f.append(f'(property "{name}" "{v}" (at {x + ox:g} {y + oy:g} {a}){h} (show_name no) (do_not_autoplace no) {FX.format(jj)})')
        for n in pins:
            f.append(f'(pin "{n}" (uuid "{uid("pin", ref, n)}"))')
        f.append(f'(instances (project "{PROJECT}" (path "/{ROOT}" (reference "{ref}") (unit 1)))))')
        self.items.append("\n".join(f))
        self.pins[ref] = pins
        self.anchor += list(set(pins.values()))
        return pins

    def power(self, name, x, y, rot=0):
        self.n += 1
        lib_id = f"power:{name}"
        sym = self.lib(lib_id)
        ref = f"#PWR{self.n:02d}" if name != "PWR_FLAG" else f"#FLG{self.n:02d}"
        oy = {"GND": 3.81}.get(name, -3.81)
        u = uid("pwr", self.n)
        self.items.append(
            f'(symbol (lib_id "{lib_id}") (at {x:g} {y:g} {rot}) (unit 1) (body_style 1) (exclude_from_sim no) (in_bom no) (on_board yes) (in_pos_files yes) (dnp no) (uuid "{u}")\n'
            f'(property "Reference" "{ref}" (at {x:g} {y:g} 0) (hide yes) {FX.format("")})\n'
            f'(property "Value" "{name}" (at {x:g} {y + oy:g} 0) {"(hide yes) " if name == "PWR_FLAG" else ""}{FX.format("")})\n'
            f'(property "Footprint" "" (at {x:g} {y:g} 0) (hide yes) {FX.format("")})\n(property "Datasheet" "" (at {x:g} {y:g} 0) (hide yes) {FX.format("")})\n'
            f'(pin "1" (uuid "{uid("pwrpin", self.n)}"))\n(instances (project "{PROJECT}" (path "/{ROOT}" (reference "{ref}") (unit 1)))))')
        self.anchor.append((round(x, 3), round(y, 3)))

    def wire(self, *pts):
        for a, b in zip(pts, pts[1:]):
            a, b = tuple(round(v, 3) for v in a), tuple(round(v, 3) for v in b)
            if a == b:
                continue
            assert a[0] == b[0] or a[1] == b[1], ("schraeger Draht", a, b)
            self.wires.append((a, b))

    def label(self, net, x, y, rot=0):
        """Netzname auf einen Draht. Hat der Draht ein freies Ende, wandert der Name in finish() dorthin."""
        self.n += 1
        self.labels.append([net, round(x, 3), round(y, 3), rot, uid("lbl", self.n)])

    def place_labels(self):
        on = lambda p, a, b: min(a[0], b[0]) <= p[0] <= max(a[0], b[0]) and min(a[1], b[1]) <= p[1] <= max(a[1], b[1])
        taken = set(self.anchor)
        for lb in self.labels:
            net, x, y, rot, u = lb
            for a, b in self.wires:
                if not on((x, y), a, b):
                    continue
                for p, q in ((a, b), (b, a)):
                    if p not in taken and sum(on(p, *w) for w in self.wires) == 1:
                        rot = (0 if p[0] < q[0] else 180) if p[1] == q[1] else (270 if p[1] < q[1] else 90)
                        lb[1:4] = [*p, rot]
                        taken.add(p)
                        break
                else:
                    continue
                break
            just = "left bottom" if lb[3] in (0, 90) else "right bottom"
            self.items.append(f'(label "{net}" (at {lb[1]:g} {lb[2]:g} {lb[3]}) {FX.format(f" (justify {just})")} (uuid "{u}"))')

    def nc(self, x, y):
        self.n += 1
        self.items.append(f'(no_connect (at {x:g} {y:g}) (uuid "{uid("nc", self.n)}"))')

    def text(self, s, x, y, size=1.27, bold=False):
        self.n += 1
        b = " (bold yes)" if bold else ""
        s = s.replace("\n", "\\n")
        self.items.append(f'(text "{s}" (exclude_from_sim no) (at {x:g} {y:g} 0) (effects (font (size {size} {size}){b}) (justify left top)) (uuid "{uid("txt", self.n)}"))')

    def frame(self, title, x1, y1, x2, y2):
        self.n += 1
        self.items.append(f'(rectangle (start {x1:g} {y1:g}) (end {x2:g} {y2:g}) (stroke (width 0.2) (type dash) (color 120 120 120 1)) (fill (type none)) (uuid "{uid("rect", self.n)}"))')
        self.text(title, x1 + 2, y1 + 2, 2.0, True)

    def finish(self, title, rev, date, comments):
        self.place_labels()
        on = lambda p, w: (min(w[0][0], w[1][0]) <= p[0] <= max(w[0][0], w[1][0]) and min(w[0][1], w[1][1]) <= p[1] <= max(w[0][1], w[1][1]))
        ends = {}
        for w in self.wires:
            for p in w:
                ends[p] = ends.get(p, 0) + 1
        pts = set(ends) | set(self.anchor)
        junc = []
        for p in pts:
            mid = sum(1 for w in self.wires if on(p, w) and p not in w)
            total = ends.get(p, 0) + 2 * mid + self.anchor.count(p)
            if total >= 3:
                junc.append(p)
        body = []
        for i, (a, b) in enumerate(self.wires):
            body.append(f'(wire (pts (xy {a[0]:g} {a[1]:g}) (xy {b[0]:g} {b[1]:g})) (stroke (width 0) (type default)) (uuid "{uid("w", i)}"))')
        for p in sorted(junc):
            body.append(f'(junction (at {p[0]:g} {p[1]:g}) (diameter 0) (color 0 0 0 0) (uuid "{uid("j", *p)}"))')
        libs = []
        for lib_id, s in self.libs.items():
            name = lib_id.split(":")[1]
            libs.append(s.replace(f'(symbol "{name}"', f'(symbol "{lib_id}"', 1))
        com = "".join(f'(comment {i} "{c}")' for i, c in enumerate(comments, 1))
        return (f'(kicad_sch (version 20260306) (generator "eeschema") (generator_version "10.0") (uuid "{ROOT}") (paper "A3")\n'
                f'(title_block (title "{title}") (date "{date}") (rev "{rev}") (company "Smart-Shisha LED") {com})\n(lib_symbols\n'
                + "\n".join(libs) + ")\n" + "\n".join(body + self.items)
                + '\n(sheet_instances (path "/" (page "1")))\n(embedded_fonts no))\n')


def build():
    s = Sch()
    GND = lambda x, y: s.power("GND", x, y)

    def shunt(ref, x, yrail, rot=0, **k):
        p = s.part(ref, x, yrail + 7.62, rot, **k)
        top, bot = sorted(p.values(), key=lambda q: q[1])
        s.wire((x, yrail), top)
        GND(*bot)
        return p

    # 1 USB-C -------------------------------------------------------------------------------------------------------
    s.frame("1  USB-C-Eingang und Schutz", 12.7, 12.7, 172.72, 109.22)
    j = s.part("J1", 40.64, 63.5, rp=(-15.24, -20.32), vp=(0, -20.32), just="left")
    s.part("F1", 73.66, 48.26, 90, rp=(0, -3.81), vp=(0, 3.81), just="bottom")
    s.wire(j["A4"], s.pins["F1"]["1"])
    s.power("VBUS", 62.23, 48.26)
    s.wire(s.pins["F1"]["2"], (134.62, 48.26))
    s.power("+5V", 86.36, 48.26)
    shunt("D1", 99.06, 48.26, 270)
    shunt("C1", 116.84, 48.26)
    shunt("C10", 134.62, 48.26)
    for pin, net in (("A5", "CC1"), ("B5", "CC2")):
        s.wire(j[pin], (63.5, j[pin][1]))
        s.label(net, 57.15, j[pin][1])
    s.wire(j["A7"], (60.96, 60.96), (60.96, 63.5))
    s.wire(j["B7"], (66.04, 63.5), (66.04, 73.66), (81.28, 73.66))
    s.wire(j["A6"], (60.96, 66.04), (60.96, 68.58))
    s.wire(j["B6"], (60.96, 68.58), (60.96, 78.74), (81.28, 78.74))
    u = s.part("U6", 91.44, 76.2, rp=(-7.62, -6.35), vp=(2.54, 6.35), just="left")
    s.label("USB_DN", 68.58, 73.66)
    s.label("USB_DP", 68.58, 78.74)
    s.power("VBUS", *u["5"])
    GND(*u["2"])
    for pin, net in (("6", "USB_DN"), ("4", "USB_DP")):
        s.wire(u[pin], (113.03, u[pin][1]))
        s.label(net, 102.87, u[pin][1])
    s.nc(*j["A8"])
    s.nc(*j["B8"])
    s.wire(j["SH"], j["A1"])
    GND(*j["A1"])
    for ref, x, net in (("R1", 129.54, "CC1"), ("R2", 147.32, "CC2")):
        p = s.part(ref, x, 81.28)
        s.wire(p["1"], (x, 72.39))
        s.label(net, x, 76.2, 90)
        GND(*p["2"])
    s.text("R1/R2 (5,1 kΩ) melden der Powerbank ein 5-V-Gerät.\nSchnelllade-Spannungen (9/12 V) werden nie angefordert.\nF1 trennt bei Kurzschluss und stellt sich selbst zurück.", 91.44, 95.25)

    # 2 LED-Ring ----------------------------------------------------------------------------------------------------
    s.frame("2  LED-Ring: Schalter mit Strombegrenzung, Pegelwandler, Stecker", 175.26, 12.7, 407.67, 109.22)
    u3 = s.part("U3", 220.98, 50.8, rp=(-7.62, -6.35), vp=(2.54, 6.35), just="left")
    s.power("+5V", 182.88, 48.26)
    s.wire((182.88, 48.26), u3["5"])
    shunt("C3", 190.5, 48.26)
    s.wire(u3["4"], (208.28, 53.34), (208.28, 62.23))
    s.label("LED_EN", 208.28, 62.23, 90)
    GND(*u3["2"])
    p = s.part("R3", 236.22, 59.69)
    s.wire(u3["3"], (236.22, 53.34), p["1"])
    s.label("ISET", 231.14, 53.34)
    GND(*p["2"])
    s.wire(u3["1"], (264.16, 48.26))
    s.label("+5V_LED", 236.22, 48.26)
    shunt("C2", 254.0, 48.26)
    p = s.part("FB1", 267.97, 48.26, 90, rp=(0, -3.81), vp=(0, 3.81), just="bottom")
    s.label("+5V_RING", 273.05, 48.26)
    shunt("C8", 289.56, 48.26)
    shunt("C11", 307.34, 48.26)
    jl = s.part("J2", 345.44, 50.8, rp=(0, -7.62), vp=(5.08, 0), just="left", lib_id="Connector_Generic_MountingPin:Conn_01x03_MountingPin")
    s.wire(p["2"], jl["1"])
    s.wire(jl["2"], (327.66, 50.8))
    s.label("LED_DIN", 328.93, 50.8)
    s.wire(jl["3"], (337.82, 53.34), (337.82, 58.42))
    GND(337.82, 58.42)
    GND(*jl["MP"])
    s.text("JST PH 2,0 mm\n1  5 V (rot)\n2  DIN (grün)\n3  GND (schwarz)", 360.68, 41.91)
    u4 = s.part("U4", 254.0, 88.9, rp=(-7.62, -6.35), vp=(2.54, 6.35), just="left")
    s.wire(u4["5"], (254.0, 73.66), (236.22, 73.66))
    s.label("+5V_LED", 241.3, 73.66)
    p = s.part("C13", 236.22, 77.47)
    GND(*p["2"])
    s.wire(u4["2"], (205.74, 86.36))
    s.label("LED_DATA", 207.01, 86.36)
    p = s.part("R11", 223.52, 91.44)
    s.wire((223.52, 86.36), p["1"])
    GND(*p["2"])
    s.wire(u4["1"], (241.3, 91.44), (241.3, 96.52))
    GND(241.3, 96.52)
    GND(*u4["3"])
    p = s.part("R12", 288.29, 86.36, 90, rp=(0, -2.54), vp=(0, 2.54), just="bottom")
    s.wire(u4["4"], p["1"])
    s.label("LED_DATA_5V", 267.97, 86.36)
    s.wire(p["2"], (304.8, 86.36))
    s.label("LED_DIN", 293.37, 86.36)
    p = s.part("R4", 190.5, 80.01)
    s.power("+3V3", *p["1"])
    s.wire(p["2"], (190.5, 93.98))
    s.label("LED_EN", 190.5, 92.71, 90)
    s.text("LED_EN (IO5) schaltet den Ring ab, R4 hält ihn ohne Firmware-Änderung an.\nU3 begrenzt auf ca. 1,7 A (1,3 bis 2,2 A) und schaltet bei Kurzschluss im Ringkabel ab.\nU4 hebt das 3,3-V-Signal auf sichere 5 V. R11 hält den Ring beim Start dunkel.", 281.94, 95.25)

    # 3 Regler ------------------------------------------------------------------------------------------------------
    s.frame("3  Regler 3,3 V", 12.7, 111.76, 120.65, 165.1)
    u2 = s.part("U2", 60.96, 129.54, rp=(-7.62, -5.08), vp=(2.54, 5.08), just="left")
    s.power("+5V", 25.4, 129.54)
    s.wire((25.4, 129.54), u2["3"])
    shunt("C4", 35.56, 129.54)
    GND(*u2["1"])
    s.wire(u2["2"], (111.76, 129.54))
    s.power("+3V3", 111.76, 129.54)
    shunt("C5", 81.28, 129.54)
    p = s.part("R5", 99.06, 137.16)
    s.wire((99.06, 129.54), p["1"])
    q = s.part("D2", 99.06, 149.86, 90)
    s.wire(p["2"], q["2"])
    s.label("PWR_LED", 99.06, 143.51)
    GND(*q["1"])
    s.text("LDO statt Schaltregler: kein Störstrahler, und die\nPowerbank sieht mehr Grundlast (bleibt eher an).", 15.24, 153.67)

    # 4 ESP32 -------------------------------------------------------------------------------------------------------
    s.frame("4  ESP32-C3-MINI-1 (fertig zugelassenes Funkmodul)", 123.19, 111.76, 289.56, 254.0)
    e = s.part("U1", 203.2, 185.42, rp=(-17.78, -18.415), vp=(2.54, 18.415), just="left")
    s.wire(e["3"], (203.2, 156.21), (243.84, 156.21))
    s.power("+3V3", 203.2, 156.21)
    for ref, x in (("C6", 223.52), ("C12", 243.84)):
        p = s.part(ref, x, 160.02)
        GND(*p["2"])
    GND(*e["1"])
    y = e["8"][1]
    s.wire(e["8"], (134.62, y))
    s.label("EN", 175.26, y)
    p = s.part("R6", 167.64, y - 3.81)
    s.power("+3V3", *p["1"])
    p = s.part("C9", 152.4, y + 3.81)
    GND(*p["2"])
    p = s.part("SW2", 134.62, y + 5.08, 270, rp=(2.54, -1.27), vp=(2.54, 1.27))
    GND(*min(p.values(), key=lambda q: -q[1]))
    for pin, net in (("5", "IO2"), ("22", "IO8"), ("23", "BOOT"), ("26", "USB_DN"), ("27", "USB_DP"), ("30", "RXD"), ("31", "TXD")):
        s.wire(e[pin], (172.72, e[pin][1]))
        s.label(net, 173.99, e[pin][1])
    for pin, net in (("18", "LED_DATA"), ("19", "LED_EN"), ("20", "SDA"), ("21", "SCL"), ("6", "ACC_INT1"), ("12", "IO0"), ("13", "IO1"), ("16", "IO10")):
        s.wire(e[pin], (237.49, e[pin][1]))
        s.label(net, 226.06, e[pin][1])
    p = s.part("R7", 134.62, 226.06)
    s.power("+3V3", *p["1"])
    q = s.part("SW1", 149.86, 238.76, 270, rp=(2.54, -1.27), vp=(2.54, 1.27))
    top = min(q.values(), key=lambda t: t[1])
    s.wire(p["2"], (134.62, top[1]), top)
    s.label("BOOT", 137.16, top[1])
    GND(*max(q.values(), key=lambda t: t[1]))
    for ref, x, net in (("R8", 167.64, "IO8"), ("R9", 182.88, "IO2")):
        p = s.part(ref, x, 226.06)
        s.power("+3V3", *p["1"])
        s.wire(p["2"], (x, 236.22))
        s.label(net, x, 236.22, 90)
    p = s.part("R10", 259.08, 226.06)
    s.wire(p["1"], (259.08, 217.17))
    s.label("IO0", 259.08, 221.615, 90)
    GND(*p["2"])
    s.text("Pins wie beim SuperMini: IO4 LED-Daten, IO6 SDA, IO7 SCL.\nNeu: IO5 LED_EN, IO3 Interrupt des Sensors.\nFlashen über USB wie bisher; klappt es nicht: BOOT halten, RESET drücken.", 193.04, 241.3)

    # 5 Sensor ------------------------------------------------------------------------------------------------------
    s.frame("5  Beschleunigungssensor (Blubber-Erkennung)", 292.1, 111.76, 407.67, 190.5)
    u5 = s.part("U5", 353.06, 156.21, rp=(-10.16, -8.89), vp=(7.62, 8.89), just="left")
    rail = 134.62
    s.power("+3V3", 299.72, rail)
    p = s.part("FB2", 309.88, rail, 90, rp=(0, -3.81), vp=(0, 3.81), just="bottom")
    s.wire((299.72, rail), p["1"])
    s.wire(p["2"], (389.89, rail))
    s.label("+3V3_S", 321.31, rail)
    s.wire(u5["9"], (u5["9"][0], rail))
    s.wire(u5["10"], (u5["10"][0], rail))
    for ref, x in (("C7", 370.84), ("C14", 389.89)):
        p = s.part(ref, x, rail + 3.81)
        GND(*p["2"])
    for pin, net in (("1", "SCL"), ("4", "SDA")):
        s.wire(u5[pin], (327.66, u5[pin][1]))
        s.label(net, 328.93, u5[pin][1])
    s.wire(u5["3"], (335.28, u5["3"][1]), (335.28, u5["2"][1]), u5["2"])
    s.wire((335.28, u5["2"][1]), (322.58, u5["2"][1]))
    s.label("+3V3_S", 323.85, u5["2"][1])
    s.wire(u5["12"], (383.54, u5["12"][1]))
    s.label("ACC_INT1", 368.3, u5["12"][1])
    s.nc(*u5["11"])
    s.wire(u5["6"], u5["8"])
    s.wire(u5["8"], u5["7"])
    s.wire(u5["7"], u5["5"])
    GND(*u5["8"])
    for ref, x, net in (("R13", 299.72, "SDA"), ("R14", 312.42, "SCL")):
        p = s.part(ref, x, 172.72)
        s.power("+3V3", *p["1"])
        s.wire(p["2"], (x, 184.15))
        s.label(net, x, 184.15, 90)
    s.text("Adresse 0x19 (SA0 = 1), wie beim bisherigen Modul.\nEin externes Modul an J3 muss auf 0x18 stehen (SDO an GND).", 325.12, 177.8)

    # 6 Erweiterung -------------------------------------------------------------------------------------------------
    s.frame("6  Lötreihe für Zusätze (nicht bestückt)", 292.1, 193.04, 407.67, 241.3)
    jx = s.part("J3", 335.28, 218.44, rp=(0, -11.43), vp=(5.08, 0), just="left")
    for pin, (net, x) in {"1": ("GND", 0), "2": ("+3V3", 0), "3": ("SDA", 1), "4": ("SCL", 1), "5": ("IO0", 1), "6": ("IO1", 1), "7": ("IO10", 1)}.items():
        if x:
            s.wire(jx[pin], (317.5, jx[pin][1]))
            s.label(net, 318.77, jx[pin][1])
    s.wire(jx["1"], (309.88, jx["1"][1]), (309.88, jx["1"][1] + 3.81))
    GND(309.88, jx["1"][1] + 3.81)
    s.wire(jx["2"], (314.96, jx["2"][1]), (314.96, jx["2"][1] - 5.08))
    s.power("+3V3", 314.96, jx["2"][1] - 5.08)
    s.text("Zum Beispiel für ein externes\nLIS2DW12-Modul, einen Taster\noder ein Mikrofon (I2S).", 353.06, 209.55)

    # 7 Testpunkte, Befestigung, Flags ------------------------------------------------------------------------------
    s.frame("7  Testpunkte (Unterseite), Befestigung", 12.7, 167.64, 120.65, 284.48)
    for i in range(10):
        ref = f"TP{i + 1}"
        net = PARTS[ref][1]["1"]
        x, y = 22.86 + 20.32 * (i % 5), 187.96 + 17.78 * (i // 5)
        s.part(ref, x, y, rp=(-2.54, -7.62), vp=(-2.54, -5.715), just="left")
        s.wire((x, y), (x, y + 3.81))
        if net in ("VBUS", "+5V", "+3V3"):
            s.wire((x, y + 3.81), (x + 5.08, y + 3.81))
            s.power(net, x + 5.08, y + 3.81)
        elif net == "GND":
            GND(x, y + 3.81)
        else:
            s.wire((x, y + 3.81), (x + (13.97 if len(net) > 8 else 11.43), y + 3.81))
            s.label(net, x + 0.635, y + 3.81)
    for i, (ref, fp) in enumerate(HOLES.items()):
        s.part(ref, 22.86 + 22.86 * i, 229.87, rp=(-2.54, -5.08), vp=(-2.54, 5.08), value="M2,5", footprint=fp, lib_id="Mechanical:MountingHole", just="left")
    s.text("H1/H2: Schrauben in die Sockel des bisherigen USB-C-Breakouts (T2 v7).\nH3/H4: Auflage innen, Höhe 1,5 mm.", 15.24, 240.03)
    for i, net in enumerate(("VBUS", "+5V", "+3V3_S", "GND")):
        x, y = 25.4 + 22.86 * i, 265.43
        s.power("PWR_FLAG", x, y)
        s.wire((x, y), (x, y + 2.54))
        if net == "GND":
            GND(x, y + 2.54)
        elif net.startswith("+3V3_S"):
            s.wire((x, y + 2.54), (x + 11.43, y + 2.54))
            s.label(net, x + 1.27, y + 2.54)
        else:
            s.wire((x, y + 2.54), (x + 7.62, y + 2.54))
            s.power(net, x + 7.62, y + 2.54)
    s.text("Hinweise für die Schaltplanprüfung (ERC): Diese Netze werden von außen versorgt.", 15.24, 275.59, 1.0)
    return s


if __name__ == "__main__":
    out = sys.argv[1]
    s = build()
    missing = (set(PARTS) | set(HOLES)) - set(s.pins)
    assert not missing, missing
    for ref, pins in s.pins.items():
        if ref in PARTS:
            want = set(PARTS[ref][1])
            assert want == set(pins), (ref, want ^ set(pins))
    txt = s.finish("ShishaLed Mainboard", "1.0", "2027-01-01",
                   ["Ersetzt SuperMini, USB-C-Breakout und Sensormodul", "Passt in T1 v6 / T2 v7", "Erzeugt mit pcb/v1/generator"])
    open(f"{out}/{PROJECT}.kicad_sch", "w", encoding="utf-8").write(txt)
    open(f"{out}/lib/ShishaLed.kicad_sym", "w", encoding="utf-8").write(kisym.LIB_TEXT)
    print("Schaltplan:", len(s.pins), "Symbole,", len(s.wires), "Draehte")

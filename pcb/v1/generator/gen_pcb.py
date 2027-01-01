#!/usr/bin/env python3
"""Baut die Platine: Umriss, Bauteile, Flaechen, USB-Leitungen von Hand, Beschriftung. Den Rest verlegt Freerouting.

Aufruf (Python mit pcbnew):
  gen_pcb.py platzieren <kicad-Ordner> <netzliste> <ausgabe.dsn>
  gen_pcb.py fertig     <kicad-Ordner> <ergebnis.ses>

Koordinaten wie im CAD des Untersetzers: Mitte von T2 = (0, 0), x zur USB-Buchse, y nach oben, Blick von oben.
"""
import json
import math
import os
import re
import sys

import pcbnew
from pcbnew import B_Cu, F_Cu, In1_Cu, In2_Cu

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from design import DNP, HOLES, NO_BOM, PARTS, T  # noqa: E402
from kisym import block  # noqa: E402

PROJECT = "ShishaLed_Mainboard"
OX, OY = 100.0, 100.0     # Lage der T2-Mitte auf dem KiCad-Blatt
REV, DATE = "1.0", "2027-01"
FPDIR = os.environ.get("KICAD10_FOOTPRINT_DIR", "/usr/share/kicad/footprints")
mm = pcbnew.FromMM


def P(x, y):
    return pcbnew.VECTOR2I(mm(OX + x), mm(OY - y))


def mech(v):
    return pcbnew.ToMM(v.x) - OX, OY - pcbnew.ToMM(v.y)


# Umriss (gegen T2 v7 geprueft): Hauptteil 45,2 x 32 mm, Nase fuer USB-Buchse und Schrauben in der Wandtasche
X0, XR, XT, YH, YT = 12.0, 57.2, 60.0, 16.0, 10.6
OUTLINE = [(X0, -YH, 1.5), (XR, -YH, 1.5), (XR, -YT, 0), (XT, -YT, 0.8), (XT, YT, 0.8), (XR, YT, 0), (XR, YH, 1.5), (X0, YH, 1.5)]

# Ref: (x, y, Drehung)
PLACE = {
    "U1": (17.7, 0, 90),
    "J1": (57.9, 0, 90), "U6": (50.0, 0, 180), "R1": (50.4, -2.75, 180), "R2": (50.4, 2.7, 180), "F1": (50.32, 4.7, 180),
    "D1": (46.75, 3.65, 270), "C1": (51.05, 10.75, 90), "C10": (45.4, 7.25, 180),
    "U3": (45.4, 11.6, 0), "R3": (45.4, 8.9, 0), "C3": (45.4, 14.5, 180), "C2": (39.6, 10.75, 270), "FB1": (35.0, 9.0, 270),
    "C8": (33.3, 5.4, 180), "C11": (28.9, 5.2, 180), "J2": (28.5, 11.1, 180), "R4": (40.3, 1.3, 0),
    "U4": (31.0, 0.0, 0), "C13": (34.6, 1.5, 0), "R12": (35.0, -0.95, 0), "R11": (28.0, -2.6, 180),
    "U2": (41.5, -9.5, 180), "C4": (47.7, -6.6, 0), "C5": (35.6, -9.5, 270), "R5": (39.3, -14.6, 0), "D2": (42.6, -14.6, 180),
    "C12": (14.6, -7.6, 180), "C6": (14.4, -9.35, 180), "R9": (18.2, -7.7, 0), "C9": (21.5, -7.7, 0), "R6": (21.5, -9.2, 0),
    "SW2": (28.2, -9.6, 0), "R10": (26.6, -5.4, 0),
    "SW1": (20.85, 12.2, 270), "R7": (17.2, 7.9, 0), "R8": (13.95, 7.9, 0),
    "U5": (52.5, -11.5, 0), "C14": (55.1, -11.9, 270), "C7": (52.4, -14.8, 0), "FB2": (48.6, -14.6, 0),
    "R13": (40.0, -2.2, 0), "R14": (40.0, -3.7, 0),
    "J3": (20.5, -14.3, 90),
}
HOLE_POS = {"H1": (57.6, -8.0), "H2": (57.6, 8.0), "H3": (16.0, -13.3), "H4": (16.0, 13.3)}
TP_POS = {"TP1": (49.6, 0.0), "TP2": (47.5, 8.5), "TP3": (37.0, 12.5), "TP4": (38.0, -12.0), "TP5": (32.0, -5.0),
          "TP6": (26.5, -5.0), "TP7": (20.5, 9.5), "TP8": (26.5, 9.5), "TP9": (32.5, 9.5), "TP10": (38.0, 1.5)}

POWER = {"VBUS", "+5V", "/+5V_LED", "/+5V_RING"}


def netlist(path):
    t, pads = open(path, encoding="utf-8").read(), {}
    for m in re.finditer(r'\(net\s+\(code "\d+"\)', t):
        b = block(t, m.start())
        name = re.search(r'\(name "([^"]*)"', b).group(1)
        for ref, pin in re.findall(r'\(node\s+\(ref "([^"]+)"\)\s+\(pin "([^"]+)"', b):
            pads[ref, pin] = name
    uuids = {}
    for m in re.finditer(r'\(comp\s+\(ref "([^"]+)"\)', t):
        uuids[m.group(1)] = re.search(r'\(tstamps "([^"]+)"', block(t, m.start())).group(1)
    return pads, uuids


def outline(board):
    def seg(a, b):
        s = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(P(*a)); s.SetEnd(P(*b))
        s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1)); board.Add(s)
    n, prev_out, first_in = len(OUTLINE), None, None
    for i, (x, y, r) in enumerate(OUTLINE):
        px, py, _ = OUTLINE[i - 1]
        qx, qy, _ = OUTLINE[(i + 1) % n]
        u = ((px - x) / math.hypot(px - x, py - y), (py - y) / math.hypot(px - x, py - y))
        v = ((qx - x) / math.hypot(qx - x, qy - y), (qy - y) / math.hypot(qx - x, qy - y))
        a, b = (x + r * u[0], y + r * u[1]), (x + r * v[0], y + r * v[1])
        if prev_out:
            seg(prev_out, a)
        else:
            first_in = a
        if r:
            c = (x + r * (u[0] + v[0]), y + r * (u[1] + v[1]))
            k = r / math.sqrt(2)
            m = (c[0] - k * (u[0] + v[0]), c[1] - k * (u[1] + v[1]))
            s = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_ARC)
            s.SetArcGeometry(P(*a), P(*m), P(*b))
            s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1)); board.Add(s)
        prev_out = b
    seg(prev_out, first_in)


def zone(board, net, layers, pts, prio, name, clearance=0.2, thermal=0.25, solid=False, minw=0.2):
    z = pcbnew.ZONE(board)
    ls = pcbnew.LSET()
    for la in layers:
        ls.AddLayer(la)
    z.SetLayerSet(ls)
    z.SetNet(board.FindNet(net))
    ol = z.Outline()
    ol.NewOutline()
    for p in pts:
        ol.Append(P(*p))
    z.SetAssignedPriority(prio)
    z.SetLocalClearance(mm(clearance))
    z.SetMinThickness(mm(minw))
    z.SetThermalReliefGap(mm(0.2))
    z.SetThermalReliefSpokeWidth(mm(thermal))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL if solid else pcbnew.ZONE_CONNECTION_THERMAL)
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    z.SetZoneName(name)
    board.Add(z)
    return z


def track(board, net, width, pts, layer=F_Cu):
    for a, b in zip(pts, pts[1:]):
        t = pcbnew.PCB_TRACK(board)
        t.SetStart(P(*a)); t.SetEnd(P(*b))
        t.SetWidth(mm(width)); t.SetLayer(layer); t.SetNet(board.FindNet(net)); t.SetLocked(True)
        board.Add(t)


def via(board, net, x, y, d=0.6, h=0.3, locked=True):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(P(x, y)); v.SetWidth(mm(d)); v.SetDrill(mm(h)); v.SetNet(board.FindNet(net)); v.SetLocked(locked)
    board.Add(v)


def text(board, s, x, y, layer=pcbnew.F_SilkS, size=1.0, rot=0, thick=None, just=0):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s); t.SetPosition(P(x, y)); t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size))); t.SetTextThickness(mm(thick or max(0.15, size * 0.15)))
    t.SetTextAngle(pcbnew.EDA_ANGLE(rot, pcbnew.DEGREES_T))
    t.SetHorizJustify({0: pcbnew.GR_TEXT_H_ALIGN_CENTER, -1: pcbnew.GR_TEXT_H_ALIGN_LEFT, 1: pcbnew.GR_TEXT_H_ALIGN_RIGHT}[just])
    if layer == pcbnew.B_SilkS:
        t.SetMirrored(True)
    board.Add(t)
    return t


def project_file(path):
    """Projektdatei mit Designregeln: deutlich groeber als die JLCPCB-Grenzen fuer 4 Lagen (0,09 mm / Bohrung 0,2 mm)."""
    cls = lambda name, width, clr, vd, vh, prio, **k: dict(
        {"name": name, "track_width": width, "clearance": clr, "via_diameter": vd, "via_drill": vh, "microvia_diameter": 0.3, "microvia_drill": 0.1,
         "diff_pair_width": 0.2, "diff_pair_gap": 0.2, "priority": prio, "pcb_color": "rgba(0, 0, 0, 0.000)", "schematic_color": "rgba(0, 0, 0, 0.000)",
         "wire_width": 6, "bus_width": 12, "line_style": 0}, **k)
    pro = {
        "board": {"design_settings": {
            "defaults": {"zones": {"min_clearance": 0.2}},
            "rules": {"min_clearance": 0.15, "min_track_width": 0.15, "min_via_diameter": 0.5, "min_through_hole_diameter": 0.3,
                      "min_via_annular_width": 0.13, "min_hole_to_hole": 0.3, "min_hole_clearance": 0.2, "min_copper_edge_clearance": 0.25,
                      "min_silk_clearance": 0.0, "min_text_height": 0.8, "min_text_thickness": 0.12, "min_resolved_spokes": 1,
                      "solder_mask_to_copper_clearance": 0.0, "use_height_for_length_calcs": True},
            "rule_severities": {"silk_overlap": "warning", "silk_over_copper": "warning", "lib_footprint_mismatch": "ignore"},
            "track_widths": [0, 0.2, 0.3, 0.5, 1.0], "via_dimensions": [{"diameter": 0, "drill": 0}, {"diameter": 0.6, "drill": 0.3}]},
            "layer_presets": [], "viewports": []},
        "meta": {"filename": f"{PROJECT}.kicad_pro", "version": 3},
        "net_settings": {"classes": [cls("Default", 0.2, 0.15, 0.6, 0.3, 2147483647), cls("Versorgung", 0.5, 0.2, 0.6, 0.3, 0),
                                     cls("3V3", 0.3, 0.15, 0.6, 0.3, 1)],
                         "meta": {"version": 4},
                         "netclass_patterns": [{"netclass": "Versorgung", "pattern": n} for n in sorted(POWER)]
                         + [{"netclass": "3V3", "pattern": n} for n in ("+3V3",)]},
        "pcbnew": {"page_layout_descr_file": ""}, "schematic": {"legacy_lib_dir": "", "legacy_lib_list": []}, "sheets": [], "text_variables": {}}
    json.dump(pro, open(path, "w", encoding="utf-8"), indent=2, ensure_ascii=False)


def place(out, netfile, dsn):
    pads, uuids = netlist(netfile)
    project_file(f"{out}/{PROJECT}.kicad_pro")
    path = f"{out}/{PROJECT}.kicad_pcb"
    if os.path.exists(path):
        os.remove(path)
    board = pcbnew.NewBoard(path)
    board.SetCopperLayerCount(4)
    for la in (In1_Cu, In2_Cu):
        board.SetLayerType(la, pcbnew.LT_POWER)
    ds = board.GetDesignSettings()
    ds.SetBoardThickness(mm(1.6))
    ds.SetAuxOrigin(P(X0, -YH))
    tb = board.GetTitleBlock()
    tb.SetTitle("ShishaLed Mainboard"); tb.SetRevision(REV); tb.SetDate("2027-01-01"); tb.SetCompany("Smart-Shisha LED")
    for n in sorted(set(pads.values())):
        board.Add(pcbnew.NETINFO_ITEM(board, n))
    outline(board)

    def add(ref, fpid, x, y, rot, value, fields, bottom=False):
        lib, name = fpid.split(":")
        fp = pcbnew.FootprintLoad(f"{out}/lib/ShishaLed.pretty" if lib == "ShishaLed" else f"{FPDIR}/{lib}.pretty", name)
        assert fp, fpid
        fp.SetFPID(pcbnew.LIB_ID(lib, name))
        fp.SetReference(ref); fp.SetValue(value)
        board.Add(fp)
        fp.SetPosition(P(x, y))
        if bottom:
            fp.Flip(P(x, y), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
        fp.SetOrientationDegrees(rot)
        fp.SetPath(pcbnew.KIID_PATH("/" + uuids[ref]))
        for k, v in fields.items():
            fp.SetField(k, v)
            f = fp.GetField(k)
            f.SetVisible(False); f.SetLayer(pcbnew.F_Fab)
        if ref == "J2":                      # fehlt in der KiCad-Modellbibliothek
            fp.Models().clear()
            md = pcbnew.FP_3DMODEL()
            md.m_Filename = "${KIPRJMOD}/lib/3d/JST_S3B-PH-SM4-TB.step"
            fp.Add3DModel(md)
        fp.SetDNP(ref in DNP)
        fp.SetExcludedFromBOM(ref in NO_BOM)
        for p in fp.Pads():
            n = pads.get((ref, p.GetNumber()))
            if n:
                p.SetNet(board.FindNet(n))
            if (ref == "U1" and p.GetSize().x > mm(1.2)) or (ref == "J1" and p.GetNumber() in ("A1", "A12", "B1", "B12")):
                p.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)
        return fp

    for ref, (typ, _, desc) in PARTS.items():
        _, val, fpid, lcsc, mpn, mfr = T[typ]
        fl = {"Description": desc, "LCSC": lcsc, "MPN": mpn, "Hersteller": mfr}
        if typ == "TP":
            add(ref, fpid, *TP_POS[ref], 0, desc, fl, bottom=True)
        else:
            add(ref, fpid, *PLACE[ref], val, fl)
    for ref, fpid in HOLES.items():
        add(ref, fpid, *HOLE_POS[ref], 0, "M2,5", {"Description": "Befestigung", "LCSC": "", "MPN": "", "Hersteller": ""})

    # USB-Daten von Hand: an der Buchse verschraenkt verbunden, dann als Paar ueber durchgehender Masse zum Modul
    DN, DP, w = "/USB_DN", "/USB_DP", 0.2
    track(board, DN, w, [(54.5, -0.75), (55.05, -0.75), (55.05, 0.25), (54.5, 0.25)])
    track(board, DP, w, [(53.6, -0.25), (52.85, -0.25), (52.85, 0.75), (53.6, 0.75)])
    track(board, DN, w, [(53.6, -0.75), (52.3, -0.75), (52.1, -0.95), (51.14, -0.95)])
    track(board, DP, w, [(52.85, 0.75), (52.65, 0.95), (51.14, 0.95)])
    g = 0.2                                     # halber Abstand der Leitungsmitten
    d = g * (math.sqrt(2) - 1)
    path = [(46.1, 0), (45.0, 0), (41.4, 3.6), (27.8, 3.6), (24.2, 7.2), (20.5, 7.2)]
    up = [(48.86, 0.95), (46.85, 0.95), (46.1, g), (45.0 + d, g), (41.4 + d, 3.6 + g), (27.8 + d, 3.6 + g), (24.2 + d, 7.2 + g), (20.1 + g, 7.2 + g), (20.1, 7.2), (20.1, 5.9)]
    lo = [(48.86, -0.95), (46.85, -0.95), (46.1, -g), (45.0 - d, -g), (41.4 - d, 3.6 - g), (27.8 - d, 3.6 - g), (24.2 - d, 7.2 - g), (20.9 + g, 7.2 - g), (20.9, 7.2 - 2 * g), (20.9, 5.9)]
    track(board, DP, w, up)
    track(board, DN, w, lo)

    # Versorgung: USB-Pads beidseitig unter der Buchse auf die Unterseite, von dort zu U6 und TP1
    for s in (1, -1):
        track(board, "VBUS", 0.35, [(54.4, 2.5 * s), (54.85, 2.3 * s), (55.6, 1.7 * s), (56.5, 1.7 * s)])
        via(board, "VBUS", 55.6, 1.7 * s)
        via(board, "VBUS", 56.5, 1.7 * s)
    via(board, "VBUS", 47.55, 0)
    track(board, "VBUS", 0.3, [(47.55, 0), (48.86, 0)])

    full = [(X0 + 0.3, -YH + 0.3), (XR - 0.3, -YH + 0.3), (XR - 0.3, -YT + 0.3), (XT - 0.3, -YT + 0.3), (XT - 0.3, YT - 0.3), (XR - 0.3, YT - 0.3), (XR - 0.3, YH - 0.3), (X0 + 0.3, YH - 0.3)]
    zone(board, "GND", [In1_Cu], full, 0, "GND L2 durchgehend")
    zone(board, "GND", [F_Cu, B_Cu], full, 0, "GND")
    zone(board, "GND", [In2_Cu], [(50.9, -YH + 0.3)] + full[1:7] + [(50.9, YH - 0.3)], 0, "GND L3 rechts")
    zone(board, "+3V3", [In2_Cu], [(12.3, -15.7), (50.3, -15.7), (50.3, -9.8), (42.7, -9.8), (42.7, 15.7), (12.3, 15.7)], 1, "3V3 L3", 0.25)
    zone(board, "+5V", [In2_Cu], [(43.2, -9.3), (50.6, -9.3), (50.6, 15.7), (43.2, 15.7)], 2, "5V L3", 0.25)
    zone(board, "VBUS", [B_Cu], [(46.9, -2.5), (57.2, -2.5), (57.2, 2.5), (46.9, 2.5)], 3, "VBUS unten", solid=True)
    zone(board, "VBUS", [F_Cu], [(51.8, 2.0), (54.9, 2.0), (54.9, 2.9), (53.7, 2.9), (53.7, 5.75), (51.1, 5.75), (51.1, 3.5), (51.8, 3.5)], 3, "VBUS", solid=True)
    zone(board, "+5V", [F_Cu], [(45.9, 4.2), (50.75, 4.2), (50.75, 6.0), (54.2, 6.0), (54.2, 9.9), (50.0, 9.9), (50.0, 15.5), (45.7, 15.5), (45.7, 12.1), (47.7, 12.1),
                                (47.7, 8.1), (45.9, 8.1)], 3, "5V", solid=True)
    zone(board, "/+5V_LED", [F_Cu], [(33.6, 9.3), (36.2, 9.3), (36.2, 11.4), (43.2, 11.4), (43.2, 12.1), (45.1, 12.1), (45.1, 13.0), (42.5, 13.0), (42.5, 15.5), (33.6, 15.5)], 3, "5V LED", solid=True)
    zone(board, "/+5V_RING", [F_Cu], [(28.95, 4.8), (33.9, 4.8), (33.9, 6.6), (36.0, 6.6), (36.0, 8.8), (31.0, 8.8), (31.0, 10.7), (29.0, 10.7), (29.0, 7.0), (28.95, 7.0)], 3, "5V Ring", solid=True)
    zone(board, "+3V3", [F_Cu], [(36.75, -13.3), (40.6, -13.3), (40.6, -5.6), (33.9, -5.6), (33.9, -9.3), (36.75, -9.3)], 3, "3V3 Waermeflaeche", solid=True)
    # Waerme- und Massevias unter dem Modul zwischen den neun Masseflaechen
    ex = PLACE["U1"][0]
    for dx in (-0.9875, 0.9875):
        for dy in (-0.9875, 0.9875):
            via(board, "GND", ex + dx, dy)
    # Masse an Stellen mit Strom oder wenig Platz fest vorgeben (nie in Loetflaechen)
    for x, y in ((43.3, 14.9), (43.3, 14.0), (45.4, 11.6), (52.2, 0), (46.15, -12.3), (46.15, -11.4), (25.5, 9.4), (25.5, 8.5), (41.2, 8.6), (41.2, 7.7), (52.5, 13.9), (52.5, 13.0)):
        via(board, "GND", x, y)
    track(board, "GND", 0.3, [(45.4, 11.6), (44.26, 11.6)])
    track(board, "GND", 0.3, [(52.2, 0), (51.14, 0)])
    via(board, "GND", 31.35, 5.4)
    track(board, "GND", 0.3, [(31.35, 5.4), (32.35, 5.4)])
    # Datenleitung zum Ring sofort nach unten, damit sie die 5-V-Flaeche oben nicht zerschneidet
    via(board, "/LED_DIN", 27.5, 6.2)
    track(board, "/LED_DIN", 0.2, [(28.5, 7.2), (27.5, 6.2)])
    # Eingang des 3,3-V-Reglers aus der 5-V-Flaeche
    for x, y in ((46.0, -5.1), (45.1, -5.4)):
        via(board, "+5V", x, y)
    track(board, "+5V", 0.5, [(46.0, -5.1), (46.75, -5.9), (46.75, -6.6), (44.65, -7.0)])
    track(board, "+5V", 0.5, [(45.1, -5.4), (44.9, -7.0)])
    # Versorgung des Funkmoduls: kurz und breit ueber C6 und C12
    for y in (-8.5, -9.4):
        via(board, "+3V3", 16.45, y)
    track(board, "+3V3", 0.4, [(15.3, -5.9), (15.3, -7.0)])
    track(board, "+3V3", 0.6, [(15.35, -7.3), (15.35, -9.35), (16.45, -9.4), (16.45, -8.5), (15.35, -8.5)])
    # Versorgung des Pegelwandlers
    via(board, "/+5V_LED", 35.0, 11.3)
    via(board, "/+5V_LED", 31.4, 2.5)
    track(board, "/+5V_LED", 0.5, [(35.0, 11.3), (35.0, 6.1), (31.4, 2.5)], B_Cu)
    track(board, "/+5V_LED", 0.4, [(31.4, 2.5), (32.8, 2.5), (33.775, 1.5), (32.69, 0.95), (32.14, 0.95)])
    # Unter dem Sensor bleibt die Oberseite frei (Vorgabe ST)
    z = pcbnew.ZONE(board)
    z.SetIsRuleArea(True); z.SetLayer(F_Cu); z.SetZoneName("Sensor frei")
    z.SetDoNotAllowTracks(True); z.SetDoNotAllowVias(True); z.SetDoNotAllowZoneFills(True); z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False)
    z.Outline().NewOutline()
    sx, sy, _ = PLACE["U5"]
    for a, b in ((-0.5, -0.5), (0.5, -0.5), (0.5, 0.5), (-0.5, 0.5)):
        z.Outline().Append(P(sx + a, sy + b))
    board.Add(z)
    for x, y in ((48.9, 7.2), (49.7, 7.2), (48.9, 8.1), (49.7, 8.1), (48.9, 9.0), (49.7, 9.0)):
        via(board, "+5V", x, y)
    for x, y in ((34.4, -6.2), (35.5, -6.2), (36.7, -6.2), (34.4, -7.1), (36.9, -7.1)):
        via(board, "+3V3", x, y)
    for y in (-12.5, -6.5):
        for x in (38.0, 39.0, 40.0):
            via(board, "+3V3", x, y)
    board.BuildConnectivity()
    pcbnew.SaveBoard(path_pcb(out), board)
    # Nur fuer den Autorouter: keine Vias in Loetflaechen (sonst laeuft beim Loeten Zinn weg)
    for fp in board.GetFootprints():
        for p in fp.Pads():
            if p.GetAttribute() == pcbnew.PAD_ATTRIB_SMD:
                la = B_Cu if fp.IsFlipped() else F_Cu
                if fp.IsFlipped():
                    continue
                z = pcbnew.ZONE(board)
                z.SetIsRuleArea(True); z.SetLayer(la)
                z.SetDoNotAllowTracks(False); z.SetDoNotAllowVias(True); z.SetDoNotAllowZoneFills(False); z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False)
                z.Outline().NewOutline()
                bb = p.GetBoundingBox()
                (x1, y1), (x2, y2) = mech(bb.GetOrigin()), mech(bb.GetEnd())
                for q in ((x1, y1), (x2, y1), (x2, y2), (x1, y2)):
                    z.Outline().Append(P(*q))
                board.Add(z)
    ok = pcbnew.ExportSpecctraDSN(board, dsn)
    s = open(dsn, encoding="utf-8").read()
    s = s.replace("(structure\n", "(structure\n    (control (via_at_smd off))\n", 1)      # keine Vias in Loetflaechen
    open(dsn, "w", encoding="utf-8").write(s)
    print("platziert:", len(board.GetFootprints()), "Footprints, DSN:", ok)


def path_pcb(out):
    return f"{out}/{PROJECT}.kicad_pcb"


if __name__ == "__main__":
    if sys.argv[1] == "platzieren":
        place(*sys.argv[2:5])
    else:
        from finish_pcb import finish
        finish(*sys.argv[2:4])

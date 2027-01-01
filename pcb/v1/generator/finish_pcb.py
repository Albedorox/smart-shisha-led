"""Zweiter Schritt nach dem Autorouter: Leitungen einlesen, Massevias setzen, Beschriftung verteilen, Flaechen fuellen."""
import math

import pcbnew
from pcbnew import B_Cu, F_Cu

import gen_pcb as g
from gen_pcb import P, mech, mm, text

F_Silk, B_Silk = pcbnew.F_SilkS, pcbnew.B_SilkS


def stitch(board, pitch=2.5, d=0.6, h=0.3, gap=0.22, hole_gap=0.35):
    """Massevias im Raster, ueberall dort, wo auf allen Lagen Platz ist."""
    gnd = board.FindNet("GND").GetNetCode()
    edge = pcbnew.SHAPE_POLY_SET()
    board.GetBoardPolygonOutlines(edge, False)
    items = [t for t in board.GetTracks()] + [p for fp in board.GetFootprints() for p in fp.Pads()]
    power = [z for z in board.Zones() if not z.GetIsRuleArea() and z.GetNetCode() != gnd]
    rules = [z for z in board.Zones() if z.GetIsRuleArea()] + [z for fp in board.GetFootprints() for z in fp.Zones()]
    layers = [F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, B_Cu]
    n = 0

    def free(pos):
        if not edge.Contains(pos) or edge.Outline(0).Distance(pos, True) < mm(0.5 + d / 2):
            return False
        for it in items:
            same = it.GetNetCode() == gnd
            pad = isinstance(it, pcbnew.PAD)
            need = mm(d / 2 + gap) if (not same or pad) else mm(0.05)
            for la in layers:
                if it.IsOnLayer(la) and it.GetEffectiveShape(la).Collide(pos, need):
                    return False
            if isinstance(it, pcbnew.PCB_VIA):
                if (it.GetPosition() - pos).EuclideanNorm() < mm(h + hole_gap):
                    return False
            elif it.HasHole() and it.GetEffectiveHoleShape().Collide(pos, mm(h / 2 + hole_gap)):
                return False
        for z in power:
            if z.Outline().Collide(pos, mm(d / 2 + 0.25)) and not z.IsOnLayer(pcbnew.In2_Cu):
                return False
        return not any(z.Outline().Collide(pos, mm(d / 2 + 0.05)) for z in rules)

    y = -g.YH + 0.9
    while y < g.YH:
        x = g.X0 + 0.9
        while x < g.XT:
            for dx, dy in ((0, 0), (0.5, 0), (-0.5, 0), (0, 0.5), (0, -0.5), (0.5, 0.5), (-0.5, -0.5), (0.8, 0), (-0.8, 0), (0, 0.8), (0, -0.8)):
                pos = P(x + dx, y + dy)
                if free(pos):
                    v = pcbnew.PCB_VIA(board)
                    v.SetPosition(pos); v.SetWidth(mm(d)); v.SetDrill(mm(h)); v.SetNetCode(gnd)
                    board.Add(v)
                    items.append(v)
                    n += 1
                    break
            x += pitch
        y += pitch
    return n


def silk(board):
    """Feste Beschriftung, danach Bauteilnummern dorthin, wo nichts verdeckt wird."""
    boxes = {F_Silk: [], B_Silk: []}

    def grow(b, m):
        return (b[0] - m, b[1] - m, b[2] + m, b[3] + m)

    def bbox(item):
        b = item.GetBoundingBox()
        a, c = mech(b.GetOrigin()), mech(b.GetEnd())
        return (min(a[0], c[0]), min(a[1], c[1]), max(a[0], c[0]), max(a[1], c[1]))

    def tbox(item):
        """Textkasten ohne den Zeilenabstand, den KiCad mitrechnet."""
        b, s = bbox(item), pcbnew.ToMM(item.GetTextSize().y)
        v, h = (0.27 * s, 0.1 * s) if abs(item.GetTextAngle().AsDegrees()) % 180 < 1 else (0.1 * s, 0.27 * s)
        return (b[0] + h, b[1] + v, b[2] - h, b[3] - v)

    for fp in board.GetFootprints():
        for p in fp.Pads():
            b = grow(bbox(p), 0.1)
            if p.IsOnLayer(pcbnew.F_Mask) or p.HasHole():
                boxes[F_Silk].append(b)
            if p.IsOnLayer(pcbnew.B_Mask) or p.HasHole():
                boxes[B_Silk].append(b)
        cy = fp.GetCourtyard(pcbnew.F_CrtYd)
        if cy.OutlineCount() and not fp.IsFlipped():
            bb = cy.BBox()
            a, c = mech(bb.GetOrigin()), mech(bb.GetEnd())
            m = 0.35 if fp.GetReference() not in ("J1", "U1") else 0.1
            boxes[F_Silk].append((min(a[0], c[0]) + m, min(a[1], c[1]) + m, max(a[0], c[0]) - m, max(a[1], c[1]) - m))
        for it in fp.GraphicalItems():
            if it.GetLayer() == F_Silk:
                boxes[F_Silk].append(grow(bbox(it), 0.03))

    def hits(b, layer):
        if b[0] < g.X0 + 0.2 or b[1] < -g.YH + 0.2 or b[3] > g.YH - 0.2 or b[2] > (g.XT if abs(b[1]) < g.YT - 0.2 and abs(b[3]) < g.YT - 0.2 else g.XR) - 0.2:
            return True
        return any(b[0] < o[2] and o[0] < b[2] and b[1] < o[3] and o[1] < b[3] for o in boxes[layer])

    fixed = [  # Text, x, y, Groesse, Drehung, Ausrichtung
        ("ShishaLed", 33.4, -5.2, 1.2, 0, 0), ("v" + g.REV, 40.3, -5.2, 0.9, 0, 0),
        ("BOOT", 20.85, 8.2, 0.9, 0, 0), ("RESET", 28.2, -7.35, 0.9, 0, 0),
        ("5V", 32.35, 7.05, 0.8, 0, 0), ("SENSOR", 51.8, -9.5, 0.8, 0, 0),
    ]
    for i, n in enumerate(("GND", "3V3", "SDA", "SCL", "IO0", "IO1", "IO10")):
        fixed.append((n, 20.5 + 2.54 * i, -12.65, 0.8, 0, 0))
    for s, x, y, size, rot, just in fixed:
        t = text(board, s, x, y, F_Silk, size, rot, 0.15, just)
        b = tbox(t)
        if hits(b, F_Silk):
            print("  fester Text beruehrt etwas:", s, [round(v, 1) for v in b])
        boxes[F_Silk].append(b)
    hidden = []
    order = sorted((fp for fp in board.GetFootprints()), key=lambda f: -len(f.Pads()))
    for fp in order:
        ref, r = fp.GetReference(), fp.Reference()
        if ref.startswith(("TP", "H")) or ref in ("J1", "J2", "J3", "SW1", "SW2"):
            r.SetVisible(False)
            continue
        r.SetTextSize(pcbnew.VECTOR2I(mm(0.8), mm(0.8))); r.SetTextThickness(mm(0.13)); r.SetKeepUpright(True)
        bb = fp.GetCourtyard(pcbnew.F_CrtYd).BBox()
        a, c = mech(bb.GetOrigin()), mech(bb.GetEnd())
        x1, x2, y1, y2 = min(a[0], c[0]), max(a[0], c[0]), min(a[1], c[1]), max(a[1], c[1])
        w, hh = 0.62 * len(ref) / 2 + 0.1, 0.5
        cx, cy = (x1 + x2) / 2, (y1 + y2) / 2
        cand = []
        for off in (0.0, 0.25, 0.5, 0.8, 1.1):
            for s in (0, 0.6, -0.6, 1.2, -1.2, 1.8, -1.8):
                cand += [(cx + s, y2 + hh - 0.15 + off, 0), (cx + s, y1 - hh + 0.15 - off, 0), (x2 + w + off, cy + s, 0), (x1 - w - off, cy + s, 0),
                         (x2 + hh - 0.1 + off, cy + s, 90), (x1 - hh + 0.1 - off, cy + s, 90)]
        if ref == "U1":
            cand = [(23.95, -6.9, 0), (24.6, 5.2, 0)] + cand
        for x, y, rot in cand:
            r.SetTextAngle(pcbnew.EDA_ANGLE(rot, pcbnew.DEGREES_T)); r.SetPosition(P(x, y))
            b = tbox(r)
            if not hits(b, F_Silk):
                boxes[F_Silk].append(b)
                break
        else:
            r.SetVisible(False)
            hidden.append(ref)
    print("  ohne sichtbare Nummer:", hidden)

    # Unterseite: Pruefpunkte und Hinweise
    def back(s, x, y, size=1.0, just=0):
        t = text(board, s, x, y, B_Silk, size, 0, 0.15, just)
        b = tbox(t)
        if hits(b, B_Silk):
            print("  Text unten beruehrt etwas:", s, [round(v, 1) for v in b])
        boxes[B_Silk].append(b)
    for ref, (x, y) in g.TP_POS.items():
        back(g.PARTS[ref][2], x, y - 1.65, 0.9)
    return back


def finish(out, ses):
    board = pcbnew.LoadBoard(g.path_pcb(out))
    before = len(board.GetTracks())
    assert pcbnew.ImportSpecctraSES(board, ses)
    print("Leitungen vorher/nachher:", before, len(board.GetTracks()))
    board.BuildConnectivity()
    print("Massevias:", stitch(board))
    back = silk(board)
    for s, x, y, size in (("ShishaLed Mainboard v" + g.REV, 30.0, -8.3, 1.3), (g.DATE + "  T1 v6 / T2 v7", 30.0, -10.4, 1.0),
                          ("LED-Ring (JST PH): 1 = 5V   2 = DIN   3 = GND", 36.6, 14.2, 0.9), ("JLCJLCJLCJLC", 50.5, -13.8, 1.0)):
        back(s, x, y, size)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    board.BuildConnectivity()
    pcbnew.SaveBoard(g.path_pcb(out), board)
    c = board.GetConnectivity()
    print("offene Verbindungen:", c.GetUnconnectedCount(True))

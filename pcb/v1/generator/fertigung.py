#!/usr/bin/env python3
"""Nutzen (2 Platinen mit Rahmen) und Bestueckungsdaten fuer JLCPCB.

Aufruf (Python mit pcbnew): fertigung.py <kicad-Ordner> <ausgabe-Ordner>
Warum ein Nutzen: Die Standard-Bestueckung braucht mindestens 70 x 70 mm, Rand und Passermarken, und Buchse und Antenne ragen ueber die Kante.
"""
import csv
import os
import re
import sys

import pcbnew

import gen_pcb as g
from design import DNP, NO_BOM, PARTS, T
from gen_pcb import P, mech, mm, text

# Drehung KiCad -> JLCPCB (interne Liste von KiBot/JLCKicadTools). Nicht gelistete Bauteile: 0 Grad, in der Vorschau pruefen.
ROT = [(r"^SOT-223", 180), (r"^SOT-23", 180), (r"^CP_Elec_", 180), (r"^JST_PH_S", 180), (r"^USB_C_HRO_TYPE-C-31-M-12", 180)]

# Nutzen in T2-Koordinaten (x) und Nutzen-Koordinaten (y)
XL, XR, YB, YT = -1.0, 70.0, -45.5, 45.5
OPEN_L, OPEN_R = 5.0, 64.0            # Fraesung laesst Antenne (x = 6,7) und USB-Buchse (x = 61,6) frei
BAR, GAP, CY = 2.5, 2.5, 21.0         # Mittelsteg +-2,5; Fraesspalt 2,5; Mitte der Platinen bei y = +-21
TABS_TOP, TABS_BOT = [(18.0, 4.0), (53.6, 4.0)], [(18.0, 4.0), (45.4, 3.2)]


def rect(x1, y1, x2, y2):
    s = pcbnew.SHAPE_POLY_SET()
    s.NewOutline()
    for p in ((x1, y1), (x2, y1), (x2, y2), (x1, y2)):
        s.Append(P(*p))
    return s


def panel(src_path, dst_path):
    board, other = pcbnew.LoadBoard(src_path), pcbnew.LoadBoard(src_path)
    single = pcbnew.SHAPE_POLY_SET()
    board.GetBoardPolygonOutlines(single, False)
    for b in (board, other):
        for d in list(b.GetDrawings()):
            if d.GetLayer() == pcbnew.Edge_Cuts:
                b.Delete(d)
    up, down = pcbnew.VECTOR2I(0, -mm(CY)), pcbnew.VECTOR2I(0, mm(CY))
    items = lambda b: list(b.GetFootprints()) + list(b.GetTracks()) + list(b.GetDrawings()) + list(b.Zones())
    for it in items(board):
        it.Move(up)
    for it in items(other):
        net = it.GetNetname() if isinstance(it, pcbnew.BOARD_CONNECTED_ITEM) else None
        nets = {p.GetNumber(): p.GetNetname() for p in it.Pads()} if isinstance(it, pcbnew.FOOTPRINT) else None
        other.Remove(it)
        it.Move(down)
        board.Add(it)
        if net is not None:
            it.SetNet(board.FindNet(net))
        if nets is not None:
            for p in it.Pads():
                p.SetNet(board.FindNet(nets[p.GetNumber()]))
    # Umriss: Rahmen + Mittelsteg + Platinen + Stege
    shape = rect(XL, YB, XR, YT)
    for s in (1, -1):
        lo, hi = sorted((s * BAR, s * (CY + g.YH + GAP)))
        shape.BooleanSubtract(rect(OPEN_L, lo, OPEN_R, hi))
    for v in (up, down):
        c = pcbnew.SHAPE_POLY_SET(single)
        c.Move(v)
        shape.BooleanAdd(c)
    holes = []
    for cy in (CY, -CY):
        for tabs, s in ((TABS_TOP, 1), (TABS_BOT, -1)):
            e = cy + s * g.YH
            for x, w in tabs:
                y1, y2 = sorted((e - s * 0.05, e + s * (GAP + 0.05)))
                shape.BooleanAdd(rect(x - w / 2, y1, x + w / 2, y2))
                n = round(w / 0.8)
                holes += [(x + (i - (n - 1) / 2) * 0.8, e + s * 0.15) for i in range(n)]
    shape.Simplify()
    assert shape.OutlineCount() == 1, shape.OutlineCount()
    chains = [shape.Outline(0)] + [shape.Hole(0, i) for i in range(shape.HoleCount(0))]
    for ch in chains:
        for i in range(ch.PointCount()):
            s = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_SEGMENT)
            s.SetStart(ch.CPoint(i)); s.SetEnd(ch.CPoint((i + 1) % ch.PointCount()))
            s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1))
            board.Add(s)

    def extra(ref, lib, name, x, y):
        fp = pcbnew.FootprintLoad(f"{g.FPDIR}/{lib}.pretty", name)
        fp.SetReference(ref); fp.Reference().SetVisible(False); fp.Value().SetVisible(False)
        board.Add(fp)
        fp.SetPosition(P(x, y))
        return fp
    for i, (x, y) in enumerate(holes):
        fp = pcbnew.FOOTPRINT(board)
        fp.SetReference(f"MB{i}"); fp.Reference().SetVisible(False); fp.Value().SetVisible(False)
        p = pcbnew.PAD(fp)
        p.SetAttribute(pcbnew.PAD_ATTRIB_NPTH); p.SetShape(pcbnew.PAD_SHAPE_CIRCLE)
        p.SetSize(pcbnew.VECTOR2I(mm(0.5), mm(0.5))); p.SetDrillSize(pcbnew.VECTOR2I(mm(0.5), mm(0.5)))
        p.SetLayerSet(pcbnew.PAD.UnplatedHoleMask())
        fp.Add(p)
        board.Add(fp)
        fp.SetPosition(P(x, y))
    for i, (x, y) in enumerate(((XL + 3, YT - 3), (XR - 3, YT - 3), (XL + 3, YB + 3), (XR - 3, YB + 3))):
        fp = extra(f"WZ{i + 1}", "MountingHole", "MountingHole_2.2mm_M2", x, y)
        p = list(fp.Pads())[0]
        p.SetSize(pcbnew.VECTOR2I(mm(2), mm(2))); p.SetDrillSize(pcbnew.VECTOR2I(mm(2), mm(2)))
    for i, (x, y) in enumerate(((XL + 10, YT - 3.4), (XR - 10, YT - 3.4), (XL + 10, YB + 3.4))):
        extra(f"FID{i + 1}", "Fiducial", "Fiducial_1mm_Mask2mm", x, y)
    text(board, "ShishaLed Mainboard v" + g.REV + "  Nutzen 2x", 34.5, YT - 3, pcbnew.F_SilkS, 1.5)
    board.GetDesignSettings().SetAuxOrigin(P(XL, YB))
    pcbnew.SaveBoard(dst_path, board)
    print(f"Nutzen {XR - XL:.0f} x {YT - YB:.0f} mm, {len(holes)} Bruchloecher, {len(chains) - 1} Fraesungen")
    return board


def assembly(board, origin, bom_path, cpl_path, copies):
    """BOM und CPL im Format von JLCPCB. copies: Anzahl gleicher Platinen im Nutzen."""
    ox, oy = origin
    seen, cpl, groups = {}, [], {}
    fps = sorted((f for f in board.GetFootprints() if f.GetReference() in PARTS and f.GetReference() not in DNP | NO_BOM),
                 key=lambda f: (re.sub(r"\d", "", f.GetReference()), int(re.sub(r"\D", "", f.GetReference())), f.GetPosition().y))
    for fp in fps:
        ref = fp.GetReference()
        seen[ref] = seen.get(ref, 0) + 1
        name = ref if seen[ref] == 1 else f"{ref}_{seen[ref]}"
        x, y = mech(fp.GetPosition())
        pkg = str(fp.GetFPID().GetLibItemName())
        rot = (fp.GetOrientationDegrees() + next((r for p, r in ROT if re.search(p, pkg)), 0)) % 360
        cpl.append([name, f"{x - ox:.3f}mm", f"{y - oy:.3f}mm", "Top", f"{rot:.0f}"])
        typ = PARTS[ref][0]
        groups.setdefault(typ, []).append(name)
    assert all(n == copies for n in seen.values()) and len(seen) == len(set(PARTS) - DNP - NO_BOM), seen
    assert len({tuple(r[1:3]) for r in cpl}) == len(cpl)
    with open(cpl_path, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        w.writerows(cpl)
    with open(bom_path, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "JLCPCB Part #"])
        for typ, refs in groups.items():
            _, val, fpid, lcsc, mpn, _ = T[typ]
            assert re.fullmatch(r"C\d+", lcsc), typ
            w.writerow([mpn, ",".join(refs), fpid.split(":")[1], lcsc])
    print(os.path.basename(bom_path), len(groups), "Positionen,", len(cpl), "Bauteile")


if __name__ == "__main__":
    kdir, out = sys.argv[1:3]
    os.makedirs(out, exist_ok=True)
    pan = panel(g.path_pcb(kdir), f"{kdir}/ShishaLed_Nutzen.kicad_pcb")
    assembly(pan, (XL, YB), f"{out}/JLCPCB_BOM_Nutzen.csv", f"{out}/JLCPCB_CPL_Nutzen.csv", 2)
    assembly(pcbnew.LoadBoard(g.path_pcb(kdir)), (g.X0, -g.YH), f"{out}/JLCPCB_BOM_Einzelplatine.csv", f"{out}/JLCPCB_CPL_Einzelplatine.csv", 1)

#!/usr/bin/env python3
"""Prueft, ob die bestueckte Platine in T2 v7 / T1 v6 passt. Aufruf: pruefe_einbau.py <platine.stl> <cad-Ordner>

Die STL kommt aus KiCad (Ursprung = Mitte von T2). Die Platine liegt mit der Unterseite auf z = 3,5 mm (Sockel des USB-C-Breakouts).
"""
import sys

import numpy as np
import trimesh

Z = 3.5
pcb = trimesh.load(sys.argv[1])
t1 = trimesh.load(sys.argv[2] + "/v6/stl/T1_Deckplatte_v6.stl")
t2 = trimesh.load(sys.argv[2] + "/v7/stl/T2_Unterschale_v7.stl")
pcb.apply_translation([0, 0, Z])
b = pcb.bounds
print(f"Platine mit Bauteilen: x {b[0][0]:.1f} bis {b[1][0]:.1f}, y {b[0][1]:.1f} bis {b[1][1]:.1f}, z {b[0][2]:.1f} bis {b[1][2]:.1f} mm")
pts, _ = trimesh.sample.sample_surface(pcb, 25000, seed=1)
pts = np.vstack([pts, pcb.vertices[:: max(1, len(pcb.vertices) // 15000)]])
ok = True
for name, m in (("T2 v7", t2), ("T1 v6", t1)):
    near = pts[(pts[:, 2] > m.bounds[0][2] - 0.1)]
    inside = near[m.contains(near)] if len(near) else near
    deep = np.array([])
    if len(inside):
        deep = trimesh.proximity.closest_point(m, inside)[1]
    bad = inside[deep > 0.02] if len(inside) else inside
    print(f"{name}: {len(bad)} von {len(pts)} Punkten im Material" + (f", tiefster {deep.max():.2f} mm bei {bad[deep[deep > 0.02].argmax()].round(1).tolist()}" if len(bad) else ""))
    ok &= not len(bad)
print(f"Luft nach oben bis T1: {t1.bounds[0][2] - b[1][2]:.1f} mm")
edge = pts[(pts[:, 2] > Z + 0.1) & (pts[:, 2] < Z + 1.5)]
near, d, _ = trimesh.proximity.closest_point(t2, edge)
side = np.abs(near[:, 2] - edge[:, 2]) < 0.05          # nur seitlich, die Auflage auf den Sockeln zaehlt nicht
i = np.where(side)[0][d[side].argmin()]
print(f"kleinster seitlicher Abstand Platinenrand zu T2: {d[i]:.2f} mm bei {edge[i].round(1).tolist()}")
print("PASST" if ok else "KOLLISION")
sys.exit(not ok)

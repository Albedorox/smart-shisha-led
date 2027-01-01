#!/usr/bin/env python3
"""Zeichnet die Platine in die Unterschale T2 v7. Aufruf: gen_einbaulage.py <cad-Ordner> <ausgabe.png>"""
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import trimesh
from matplotlib.patches import Circle, FancyBboxPatch, Rectangle

t2 = trimesh.load(sys.argv[1] + "/v7/stl/T2_Unterschale_v7.stl")
fig, ax = plt.subplots(figsize=(11, 9.2), dpi=130)
for z, c, lw in ((2.6, "#c9c4ba", 0.9), (6.7, "#4a4640", 1.4)):
    for d in t2.section(plane_origin=[0, 0, z], plane_normal=[0, 0, 1]).discrete:
        ax.plot(d[:, 0], d[:, 1], color=c, lw=lw, zorder=1)
ax.add_patch(FancyBboxPatch((13.5, -14.5), 42.2, 29, boxstyle="round,pad=1.5", fc="#2f7d4f", ec="#1d5233", zorder=2))
ax.add_patch(Rectangle((56, -10.6), 4.0, 21.2, fc="#2f7d4f", ec="none", zorder=2))
part = lambda x, y, w, h, c: ax.add_patch(Rectangle((x, y), w, h, fc=c, ec="#222", lw=0.6, zorder=3))
part(6.7, -6.6, 5.4, 13.2, "#d9a441")
part(12.1, -6.6, 11.2, 13.2, "#d5d8dc")
part(54.2, -4.5, 7.3, 9, "#b8bcc2")
part(23.6, 7.9, 9.9, 7.6, "#f3ead2")
part(51.5, -12.5, 2, 2, "#111")
for x, y in ((57.6, 8), (57.6, -8), (16, 13.3), (16, -13.3)):
    ax.add_patch(Circle((x, y), 1.35, fc="white", ec="#222", lw=0.8, zorder=4))
note = lambda s, xy, t, ha="center": ax.annotate(s, xy, t, ha=ha, va="center", fontsize=11, arrowprops=dict(arrowstyle="-", color="#333", lw=0.9), zorder=6,
                                                 bbox=dict(fc="white", ec="#bbb", boxstyle="round,pad=0.35"))
note("USB-C (Strom und\nProgrammieren)", (55.5, 0), (39, 0))
note("Schrauben 2,5 x 4 in die\nvorhandenen Sockel", (57.6, 8), (47, 27))
note("Stecker zum LED-Ring", (28.5, 15.2), (18, 27))
note("Antenne ragt frei\nin die Mitte", (8, 2), (-14, 16))
note("Funkmodul\nESP32-C3-MINI-1", (17, -3), (-14, -8))
note("Sensor, 6 mm neben\nder Verschraubung", (52.5, -12.5), (40, -33))
note("Auflage innen: Ring 1,5 mm hoch\n(T4) unter beide Löcher", (16, -13.3), (2, -34))
note("Platz des SuperMini wird frei", (-47, 0), (-36, -24))
ax.plot([28.5, 27, 12, 2], [16, 21, 33, 39.5], color="#c0392b", lw=2.2, zorder=3)
note("Kabel zum Ring", (12, 33), (-8, 47))
ax.set_aspect("equal"); ax.set_xlim(-65, 66); ax.set_ylim(-65, 65); ax.axis("off")
ax.set_title("Neue Platine in der vorhandenen Unterschale T2 v7 (Blick von oben)", fontsize=14, pad=4)
plt.tight_layout(); plt.savefig(sys.argv[2])

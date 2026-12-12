# U-Diffusorring v1 (2026-12-12)

Umgedrehtes U, das über die 24 LEDs des Rings gelegt wird, damit die einzelnen LEDs durch das Glas nicht mehr als Punkte zu sehen sind. Lose aufgelegt, keine Schrauben; der Innenschenkel zentriert ihn an der Innenkante der Platine.

![Schnitt](schnitt_diffusorring_v1.png)

| | Wert |
|---|---|
| Innenschenkel | r 34,4–35,6, steht auf dem Boden der Ring-Einfassung (z 16,4), 0,3 mm Luft zur Platinen-Innenkante (Ø 71,8) |
| Außenschenkel | r 43,9–45,1, steht auf der T1-Oberfläche (z 18) direkt außerhalb der Einfassung |
| Kanal innen | r 35,6–43,9, 2,0 mm hoch: 0,4 mm Luft über LEDs (1,6) und M2-Köpfen (≤ 1,6) |
| Decke | 1,0 mm (Streuschicht), Fase 0,8 außen oben für die Glaswölbung |
| Oberkante eingebaut | z 21 (3 mm über T1); Glas bei r 47,5 gemessen ca. z 21,5 und steigt nach innen |
| Volumen | 4,2 cm³ |

Geprüft (trimesh/manifold): kein Überlapp mit T1 v6, LEDs (5,4 × 5,4) und M2-Köpfen (Ø 3,8).

**Druck:** `P_Diffusorring_v1.stl` liegt schon druckfertig: Decke unten auf dem Bett, Schenkel nach oben, kein Support. Weißes oder naturfarbenes (transparentes) PETG/PLA, 0,2 mm Schichten, 100 % Infill. Die Decke hat damit 5 Schichten. Mehr Streuung: `dif_top` größer, aber dann `dif_gap` kleiner (Glas).

**Parameter** (SolidCraft `P_Diffusorring_v1.sc`): `ring_id`, `ring_od`, `ring_clear`, `pcb_t`, `led_h`, `dif_gap` 0,4, `dif_top` 1,0, `dif_leg` 1,2, `dif_in_clear` 0,3, `dif_out_clear` 0,1, `dif_ch` 0,8. Profil `S_Diffusor_Profil` auf XZ, um Z gedreht, danach um `z_topd` in Druckstellung verschoben.

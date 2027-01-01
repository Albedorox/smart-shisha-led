# Eigene Platine: ShishaLed Mainboard v1.0

Eine Platine statt drei Modulen. Sie ersetzt den ESP32-C3 SuperMini, das USB-C-Breakout und das Sensormodul. Der LED-Ring bleibt ein Kaufteil und wird mit einem 3-poligen Stecker angeschlossen.

**Stand:** Schaltplan, Layout und Fertigungsdaten sind fertig und am Rechner geprüft. Es wurde noch nichts gefertigt und nichts bestellt. Vor der Bestellung bitte den [Sensortest](#vor-der-bestellung-sensortest-5-minuten) machen.

![Platine schräg von oben](v1/bilder/platine_schraeg.png)

## Was sich ändert

| | Bisher | Neue Platine |
|---|---|---|
| Elektronik | SuperMini, USB-C-Breakout, Sensormodul, Elko, Widerstand | 1 Platine, 48 × 32 mm, bei JLCPCB fertig bestückt |
| Litzen zu löten | 9 (R1–R3, S1–S4, P1, P2) | 3, nur das Kabel am LED-Ring |
| USB-Anschlüsse | 2 (Strom und Programmieren), nie gleichzeitig | 1 für beides |
| Datenleitung zum Ring | 3,3 V (knapp unter dem, was die LEDs bei 5 V laut Datenblatt verlangen) | 5 V über Pegelwandler |
| Ringstrom | ungeschützt | elektronisch begrenzt auf ca. 1,7 A und abschaltbar |
| Gehäuse | T1 v6, T2 v7 | unverändert, nichts neu drucken |
| Firmware | 0.11.0 | unverändert, gleiche Pins und gleiche Sensoradresse |

## Einbau

![Lage der Platine in T2](v1/bilder/einbaulage.png)

1. Unter die beiden inneren Löcher (H3, H4) je einen Distanzring **T4** (1,5 mm hoch) mit doppelseitigem Klebeband kleben. Dort keine Metallschrauben verwenden, die Antenne ist nah.
2. Die Platine etwa 2 mm zur Mitte versetzt in T2 legen und dann **nach außen schieben**, bis die USB-Buchse in der Wandöffnung sitzt. Die Platinenkante rutscht dabei in die Tasche der Wand.
3. Zwei **Blechschrauben 2,5 × 4** in die vorhandenen Sockel drehen (H1, H2). Es sind dieselben Schrauben, die heute das Breakout halten. Zur Wand ist nur Platz für einen Kopf bis etwa Ø 3,9 mm. Ein größerer Kopf muss an der Wandseite etwas abgefeilt werden, genau wie beim Breakout.
4. Ringkabel in J2 stecken. Gebraucht wird ein Kabel mit **JST-PH-Stecker, 3-polig, 2,0 mm**, Litze AWG 24 (damit ist der Stecker [für 2 A ausgelegt](https://cdn.sparkfun.com/assets/0/e/f/7/2/ePH.pdf)).

| J2 | Signal | Ring |
|---|---|---|
| Pin 1 (auf der Platine mit „5V“ beschriftet) | +5 V | 5V |
| Pin 2 (Mitte) | Daten | DI |
| Pin 3 | GND | GND |

> Fertige JST-Kabel haben oft eine andere Farbreihenfolge. Vor dem ersten Einstecken mit dem Multimeter prüfen, dass Pin 1 wirklich an 5V des Rings geht.

## Vor der Bestellung: Sensortest (5 Minuten)

Der Sensor sitzt künftig auf der Platine in der Unterschale. Bisher klebt er unter der Deckplatte, und nur dort ist die Blubber-Erkennung bewiesen (9 bis 12 × Ruhe). Ob in der Unterschale genug ankommt, lässt sich mit dem jetzigen Gerät testen:

1. Sensormodul unter der Deckplatte lösen und mit dem gleichen dünnen Klebeband, Isolierband darunter, **auf die Platine des USB-C-Breakouts oder direkt daneben auf den Boden von T2** kleben.
2. Untersetzer zuschrauben, Shisha aufsetzen, in der Web-App die Ruhe neu messen.
3. Fünf normale Züge machen und die Werte ablesen.

| Ergebnis | Bedeutung |
|---|---|
| mindestens 6 × Ruhe | Platine so bestellen |
| 4 bis 6 × Ruhe | geht, aber die Schwelle muss niedriger stehen |
| unter 4 × Ruhe | nicht so bestellen. Dann bekommt der Sensor ein eigenes kleines Modul an der Lötreihe J3 |

Die Lötreihe J3 (GND, 3V3, SDA, SCL, IO0, IO1, IO10) ist dafür schon vorgesehen. Ein externes LIS2DW12-Modul braucht dort die Adresse 0x18 (SDO an GND) und eine kleine Änderung in der Firmware, weil sie zuerst den Sensor auf der Platine nimmt.

## Kosten (Schätzung, Stand 1. Januar 2027)

Grundlage sind die Preislisten von [LCSC](https://www.lcsc.com) und die [Bestückungspreise von JLCPCB](https://jlcpcb.com/help/article/pcb-assembly-price). Den verbindlichen Preis zeigt JLCPCB nach dem Hochladen an, vor dem Bezahlen.

| Menge | Bauteile | Bestückung und feste Gebühren | Leiterplatten | Summe ohne Versand und Steuer | je Stück |
|---|---|---|---|---|---|
| 4 Stück (2 Nutzen bestückt, 5 Nutzen gefertigt) | ca. 21 $ | ca. 85 bis 95 $ | ca. 30 bis 60 $ | ca. 140 bis 175 $ | ca. 35 bis 45 $ |
| 10 Stück (5 Nutzen) | ca. 53 $ | ca. 90 bis 105 $ | ca. 30 bis 60 $ | ca. 175 bis 220 $ | ca. 18 bis 22 $ |
| 100 Stück (50 Nutzen) | ca. 415 $ | ca. 100 bis 150 $ | ca. 100 bis 150 $ | ca. 615 bis 715 $ | ca. 6 bis 7 $ |

- Die Bauteile einer Platine kosten zusammen rund 4 $, davon das Funkmodul 2,15 $ und der Sensor 0,55 $.
- Der Preis der Leiterplatten ist der unsicherste Posten. Für Nutzen gilt der bekannte Sonderpreis für kleine Platinen [nicht](https://jlcpcb.com/help/article/in-what-cases-will-there-be-charged-extra).
- Dazu kommen Versand, 19 % Einfuhrumsatzsteuer und Zoll. Für Pakete bis 150 € gilt seit Juli 2026 eine [Pauschale von 3 € je Warenart](https://www.evz.de/themen/einkaufen-digitales/online-handel/zollpauschale-eu/).
- LED-Ring, Kabel und Gehäuse sind nicht enthalten.

## Bestellen bei JLCPCB

Alle Dateien liegen in [`v1/fertigung`](v1/fertigung). Bestellt wird der **Nutzen**: zwei Platinen in einem Rahmen (71 × 91 mm). Die Standard-Bestückung verlangt mindestens 70 × 70 mm, einen Rand und Passermarken, und Buchse und Antenne ragen über die Platinenkante.

1. Auf jlcpcb.com anmelden, „Order now“, `JLCPCB_Gerber_Nutzen.zip` hochladen.
2. Leiterplatte einstellen:

   | Feld | Wert |
   |---|---|
   | Layers | 4 |
   | PCB Qty | 5 |
   | Different Design | 1 |
   | Delivery Format | Panel by Customer, 2 Platinen je Nutzen |
   | PCB Thickness | 1,6 mm |
   | Surface Finish | **ENIG** oder **LeadFree HASL** (voreingestellt ist bleihaltig, das ist nicht RoHS-konform und darf nicht verkauft werden) |
   | Via Covering | Tented |
   | Mark on PCB | Order Number (Specify Position), der Platzhalter steht auf der Unterseite |

3. „PCB Assembly“ einschalten: **Standard**, **Top Side**, Menge 2 oder 5, Rand und Passermarken „Added by Customer“, **Confirm Parts Placement: Yes**.
4. `JLCPCB_BOM_Nutzen.csv` und `JLCPCB_CPL_Nutzen.csv` hochladen. Alle 21 Positionen müssen gefunden werden. Fehlt eine, steht unten eine Alternative.
5. In der Vorschau die Ausrichtung mit [`bestueckung.png`](v1/bilder/bestueckung.png) vergleichen. Der Bestückungsplan enthält die üblichen Drehkorrekturen, sie ließen sich ohne JLCPCB-Konto aber nicht prüfen. Besonders ansehen:

   | Teil | So muss es liegen |
   |---|---|
   | U1 Funkmodul | Antenne zeigt nach links über die Platinenkante |
   | J1 USB-C | Öffnung zeigt nach rechts über die Platinenkante |
   | J2 Ringstecker | Öffnung zeigt nach oben zur Platinenkante |
   | U2, U3, U4, U5, U6 | Punkt für Pin 1 am Dreieck im Aufdruck |
   | C1, C2 | Plus an der Seite mit dem „+“ |
   | D1 | Strich zeigt nach oben, zur Sicherung F1 |
   | D2 | Kathode rechts |

6. Preis prüfen, erst dann bezahlen.

![Nutzen mit zwei Platinen](v1/bilder/nutzen.png)

**Alternativen bei leerem Lager** (gleiche Bauform): Funkmodul ESP32-C3-MINI-1-N4 (C2838502), Kondensator 100 nF 0603 (C1591).

## Inbetriebnahme

1. Ohne Ring per USB-C anstecken. Die grüne LED D2 muss schwach leuchten. Auf der Unterseite am Prüfpunkt „3V3“ 3,2 bis 3,4 V messen.
2. Firmware flashen wie in [`docs/flashen.md`](../docs/flashen.md). Board und Partitionen bleiben gleich. Wird kein Anschluss gefunden: BOOT halten, RESET drücken, BOOT loslassen. Das Modul trägt die neue Chip-Revision 1.1, [alte Firmware-Dateien laufen darauf nicht](https://documentation.espressif.com/ar2024-009_en.html). Das Boardpaket 4.0.0 aus der CI ist neu genug.
3. Ring anstecken, Web-App öffnen, Licht testen, Sensor-Ruhe messen.

## Schaltplan und Bauteile

[Schaltplan als PDF](v1/Schaltplan.pdf) · [Bauteilliste](v1/fertigung/JLCPCB_BOM_Einzelplatine.csv) · [3D-Modell (STEP)](v1/ShishaLed_Mainboard.step)

![Schaltplan](v1/bilder/schaltplan.png)

| Entscheidung | Grund |
|---|---|
| Fertiges Funkmodul ESP32-C3-MINI-1 statt einzelnem Chip | Die Funkprüfung des Moduls ist vorhanden, gleiche Firmware wie bisher |
| Linearregler LDL1117S33 statt Schaltregler | kein Störstrahler, und die Powerbank sieht etwas mehr Grundlast |
| Lastschalter SY6280 mit Strombegrenzung | Ein Kurzschluss im Ringkabel schaltet nur den Ring ab. Über IO5 kann die Firmware den Ring später ganz stromlos machen |
| Sicherung F1, Überspannungsschutz D1, ESD-Schutz U6 | Schutz an der einzigen Buchse, die Nutzer anfassen |
| 4 Lagen mit durchgehender Massefläche | weniger Abstrahlung, bessere Chancen bei der EMV-Messung |
| Sensor 6 mm neben der Schraube H1 | beste Ankopplung ans Gehäuse, weit weg vom warmen Regler |

Neue Anschlüsse gegenüber dem SuperMini: IO5 schaltet den Ring (ohne Firmware-Änderung ist er an), IO3 ist der Interrupt des Sensors. Beides nutzt die Firmware noch nicht.

## Was geprüft ist und was nicht

| Prüfung | Ergebnis |
|---|---|
| Schaltplanprüfung (ERC, KiCad 10) | 0 Fehler, 0 Warnungen |
| Layoutprüfung (DRC) mit Abgleich gegen den Schaltplan | 0 Fehler, 0 Warnungen, 0 offene Verbindungen |
| Einbau gegen T1 v6 und T2 v7 (STL) | keine Kollision, auch nicht beim Einschieben. 1,0 mm Luft nach oben, 0,4 mm zur Wand |
| Gerber mit einem zweiten Programm gelesen | Kupfer, Bohrungen und Umriss passen zusammen |
| Echte Platine | **noch nicht gebaut** |
| Empfindlichkeit des Sensors in der Unterschale | **offen**, siehe Sensortest |
| USB-Stecker | Die Buchse sitzt 1 mm hinter der Außenwand. Bei Steckern mit sehr dickem Gehäuse am Prototyp ausprobieren |
| Höhe der Ringbuchse J2 | 5,5 mm laut [JLCPCB-Teileseite](https://jlcpcb.com/partdetail/C265101), 1,4 mm Luft nach oben |

**Für einen Verkauf:** Das zugelassene Modul spart die teure Funkprüfung des Senders. Das fertige Gerät braucht trotzdem eine eigene EMV-Messung, technische Unterlagen und die CE-Erklärung. Auf der Platine steht deshalb noch kein CE-Zeichen.

## Ordner und Neuerzeugung

| Pfad | Inhalt |
|---|---|
| `v1/kicad/` | KiCad-10-Projekt (Schaltplan, Platine, Nutzen, eigene Footprints) |
| `v1/fertigung/` | Gerber, Bauteilliste (BOM) und Bestückungsplan (CPL) |
| `v1/generator/` | Skripte, die alles erzeugen. Bauteile und Netze stehen an einer Stelle: `design.py` |

Wer im KiCad-Programm von Hand weiterarbeitet, braucht die Skripte nicht. Ablauf für eine Neuerzeugung (KiCad 10, Freerouting 2.6):

```bash
cd pcb/v1/generator
python3 gen_sch.py ../kicad && python3 gen_fp.py ../kicad                 # Schaltplan, Footprints
kicad-cli sch export netlist -o /tmp/netz.net ../kicad/ShishaLed_Mainboard.kicad_sch
python3 gen_pcb.py platzieren ../kicad /tmp/netz.net /tmp/platine.dsn     # Bauteile, Flächen, USB
java -jar freerouting.jar -de /tmp/platine.dsn -do leitungen.ses -mp 30   # nur nach Änderungen am Layout
python3 gen_pcb.py fertig ../kicad leitungen.ses                          # Leitungen, Massevias, Beschriftung
python3 fertigung.py ../kicad ../fertigung && ./export.sh "$(realpath ..)"
```

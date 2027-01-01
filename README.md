# Smart Shisha LED-Untersetzer

3D-gedruckter LED-Untersetzer für eine Shisha: ESP32-C3 SuperMini, 24 × WS2812 LED-Ring, SW-420-Vibrationssensor zur Zugerkennung und lokale Web-App über einen eigenen WLAN-Access-Point (ohne Cloud).

## Inhalt

| Ordner | Inhalt |
|---|---|
| `docs/bauanleitung.md` | Bauanleitung mit Bildern: Teile, Einschmelzmuttern, Montage, Verdrahtung, Test, Fehlersuche |
| `docs/planung/` | Planungsdokumente 01–11 (Anforderungen, Hardware, Mechanik, Firmware, Web-App, API, Wireframes, CAD, Tests, offene Punkte, Umsetzungsplan) |
| `docs/planung/fotos/` | Fotos und Skizzen der realen Bauteile |
| `ShishaLed/` | Firmware (Arduino-Sketch): Sensor, LED-Ring, WLAN „ShishaLed“, HTTP-API nach 06 |
| `web/` | Quelle der Web-App; `python3 tools/gen_web_page.py` erzeugt daraus `ShishaLed/web_page.h` |
| `test/host/` | Host-Tests der Kernlogik (`make` im Ordner, braucht nur g++; `make parity` vergleicht die Effekt-Vorschau der Web-App mit der Firmware, braucht node) |
| `test/emulator/` | echte Firmware als PC-Programm, um die Web-App ohne Untersetzer zu testen |
| `test/b0_hardware/` | Testsketches für die Hardware-Verifikation (B0) |
| `cad/` | SolidCraft-Modell, Parameter, Ansichten, STL |
| `pcb/` | Eigene Platine (Entwurf v1.0, noch nicht gefertigt): Schaltplan, Layout, Fertigungsdaten für JLCPCB, Bestellanleitung |

Einstieg: [`docs/planung/00_README.md`](docs/planung/00_README.md).

## Firmware bauen

- Arduino IDE 2.x mit Boardpaket „esp32“ von Espressif (CI: 4.0.0), Board „ESP32C3 Dev Module“, *USB CDC On Boot: Enabled*, *Partition Scheme: Minimal SPIFFS (1.9MB APP with OTA/128KB SPIFFS)*.
  Die Partitionstabelle liegt auch als `ShishaLed/partitions.csv` im Sketch und wird automatisch genommen; die Menüauswahl sorgt nur dafür, dass die IDE die richtige Größengrenze (1,875 MB statt 1,25 MB) anzeigt.
- Bibliothek „Adafruit NeoPixel“ (ab B2), „ArduinoJson“ 7 (ab B3). Die genauen Versionen werden beim ersten Gerätebuild festgehalten.
- Host-Tests: `cd test/host && make` (läuft auch automatisch bei jedem Pull Request).

## Status

Phase A (Planung) abgeschlossen, Phase B (Umsetzung) in Stufen freigegeben am 2026-10-24.

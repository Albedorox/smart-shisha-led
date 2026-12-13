# 06 – HTTP-API und JSON-Datenverträge

Stand: 2026-10-23 · Phase A · Alle Beispielwerte in diesem Dokument sind **Beispiele zur Formatbeschreibung**, keine Messwerte. Die Firmware liefert ausschließlich ihren tatsächlichen Zustand.

## 1. Allgemeine Regeln

| Regel | Festlegung |
|---|---|
| Basis | `http://192.168.4.1`, Port 80 |
| Format | JSON, UTF-8, `Content-Type: application/json; charset=utf-8` |
| Request-Body | nur bei POST; `Content-Type: application/json` erforderlich; max. 512 Byte |
| Zahlen | Ganzzahlen; Zeiten in ms; Helligkeit/Farbkanäle 0–255 |
| Unbekannte Felder | werden abgelehnt (400 `unknown_field`) – verhindert stille Tippfehler |
| Validierung | alles oder nichts: bei einem Fehler wird nichts übernommen |
| Caching | API: `Cache-Control: no-store`; `/`: `Cache-Control: no-cache` + `ETag` = Firmware-Build |
| CORS | keine CORS-Header (nur Same-Origin) |
| Authentifizierung | keine (offener AP, siehe 01 SAF-01) |
| Gleichzeitigkeit | Der Server bearbeitet Anfragen nacheinander in der Hauptschleife. Jede Anfrage ist atomar. Bei konkurrierenden Änderungen gilt *last write wins*; `configVersion` und `lbVersion` machen Änderungen anderer Clients sichtbar. Wartende Verbindungen puffert der TCP-Stack; bei Überlast antwortet der Server ggf. verspätet, nie mit Teilzuständen. |

### 1.1 Fehlerformat (alle Fehler)

```json
{
  "ok": false,
  "error": {
    "code": "validation_failed",
    "field": "redMs",
    "message": "Die Zeit bis Rot muss größer als die Zeit bis Gelb sein."
  }
}
```

`field` ist optional. `message` ist deutscher Klartext für die direkte Anzeige.

### 1.2 Fehlercodes

| HTTP | `code` | Bedeutung |
|---|---|---|
| 400 | `invalid_json` | Body ist kein gültiges JSON oder kein Objekt |
| 400 | `unknown_field` | Feld nicht vorgesehen |
| 400 | `invalid_type` | falscher Datentyp |
| 400 | `out_of_range` | Wert außerhalb des Bereichs |
| 400 | `validation_failed` | Kombination ungültig (z. B. Rot ≤ Gelb) |
| 400 | `invalid_name` | Name zu lang, ungültiges UTF-8 oder Steuerzeichen |
| 400 | `confirmation_required` | Reset ohne `"confirm": true` |
| 400 | `empty_patch` | keine änderbaren Felder übergeben |
| 403 | `forbidden_host` | Host-Header ist nicht die Geräteadresse (Schutz gegen DNS-Rebinding) |
| 404 | `not_found` | Pfad unbekannt |
| 405 | `method_not_allowed` | falsche Methode (Header `Allow` gesetzt) |
| 409 | `not_available` | Aktion braucht Hardware, die nicht verbaut ist (z. B. Ruhe messen ohne LIS2DW12) |
| 413 | `payload_too_large` | Body > 512 Byte |
| 415 | `unsupported_media_type` | kein `application/json` |
| 500 | `internal_error` | unerwarteter Zustand (soll nie auftreten; wird geloggt) |

## 2. `GET /`

Liefert die Weboberfläche (eine Datei, gzip). Header: `Content-Type: text/html; charset=utf-8`, `Content-Encoding: gzip`. Alle anderen Nicht-API-Pfade → 404 (keine Umleitung, kein Captive Portal, D-21).

## 3. `GET /api/status`

Zentrale Statusabfrage, Polling standardmäßig alle 250 ms (nur solange die Seite sichtbar ist). Größenziel ≤ 1 KB.

### Response 200

```json
{
  "ok": true,
  "uptimeMs": 734512,
  "mode": "smart",
  "phase": "pull",
  "pull": {
    "active": true,
    "elapsedMs": 2380,
    "player": "Alex",
    "seq": 17
  },
  "led": {
    "r": 202, "g": 255, "b": 0,
    "brightness": 64,
    "effectiveBrightness": 64,
    "limited": false,
    "on": true
  },
  "config": {
    "mode": "smart",
    "yellowMs": 3000,
    "redMs": 6000,
    "tailMs": 1000,
    "brightness": 64,
    "steadyColor": { "r": 255, "g": 160, "b": 60 },
    "diagnostic": false,
    "idleGlow": true,
    "thresholdPct": 400,
    "sensorAxes": "vertical"
  },
  "configVersion": 4,
  "sensor": {
    "type": "lis2dw12",
    "levelActive": false,
    "hasPulse": true,
    "lastPulseAgoMs": 140,
    "pulsesInWindow": 23,
    "windowMs": 10000,
    "fault": "none",
    "sampleIntervalMs": 10,
    "i2cChipId": 68,
    "accel": {
      "state": "ready",
      "address": 25,
      "active": false,
      "levelMg": 0.84,
      "restMg": 0.81,
      "thresholdMg": 3.24,
      "peakMg": 3.9,
      "noiseMg": 0.45,
      "flat": true,
      "rebases": 0,
      "i2cErrors": 0,
      "fifoOverruns": 0
    }
  },
  "player": { "current": "Alex" },
  "session": {
    "pullCount": 12,
    "lbVersion": 9,
    "lastPull": {
      "player": "Sam",
      "durationMs": 4710,
      "endedAtMs": 702001,
      "truncated": false,
      "diagnostic": false
    }
  },
  "system": {
    "deviceName": "Smart Shisha LED-Untersetzer",
    "fwVersion": "1.0.0",
    "build": "2026-11-02",
    "ssid": "Shisha-LED-Control",
    "ip": "192.168.4.1",
    "ledCount": 24,
    "fadeMs": 1000,
    "clients": 1
  }
}
```

Feldregeln:

| Feld | Regel |
|---|---|
| `phase` | `idle` \| `pull` \| `fade` (04 §6.1) |
| `pull` | bei `active = false`: `elapsedMs = 0`, `player = null`, `seq` = letzte Zugnummer |
| `led.r/g/b` | logische Farbe vor Helligkeit; bei Modus `off` oder Phase `idle` im Smart-Modus `0,0,0` und `on = false` |
| `sensor.lastPulseAgoMs` | `null`, wenn `hasPulse = false` |
| `sensor.fault` | `none` \| `stuck_active` \| `sensor_lost` (LIS2DW12 antwortet seit 0,5 s nicht, die Firmware verbindet jede Sekunde neu) |
| `sensor.type` | `lis2dw12` \| `sw420`. Die Firmware sucht den LIS2DW12 beim Einschalten an I²C 0x19/0x18 (GPIO6/7, WHO_AM_I 0x44); ohne ihn gilt der SW-420 an GPIO0 |
| `sensor.levelActive` | LIS2DW12: Blubbern über der Schwelle (nach Einsatzprüfung 3 von 4 Fenstern); SW-420: Pegel am Eingang |
| `sensor.hasPulse`, `lastPulseAgoMs`, `pulsesInWindow` | LIS2DW12: ein „Impuls“ ist ein 100-ms-Fenster über der Schwelle |
| `sensor.i2cChipId` | WHO_AM_I des Chips an I²C (dezimal, 68 = 0x44 = LIS2DW12), `null` wenn keiner antwortet. Hilft beim Erkennen eines falschen Moduls (0x43 = LIS2DS12) |
| `sensor.accel` | `null` beim SW-420 |
| `sensor.accel.state` | `calibrating` (ca. 4 s nach dem Start, 3 s nach „Ruhe neu messen“) \| `ready` \| `lost` |
| `sensor.accel.levelMg` … `noiseMg` | Effektivwert (RMS) im Band 20–150 Hz in mg, zwei Nachkommastellen, `null` solange unbekannt. `levelMg` über 0,5 s, `restMg` Median der ruhigen Fenster, `thresholdMg = restMg × thresholdPct / 100`, `peakMg` höchster Pegel der letzten 10 s, `noiseMg` Datenblattrauschen der gewählten Achsen |
| `sensor.accel.flat` | `false`, wenn der Sensor stark geneigt sitzt (weniger als 85 % der Schwerkraft auf der Hochachse des Chips) |
| `sensor.accel.rebases` | wie oft ein Dauerpegel (über 60 s) als neue Ruhe übernommen wurde |
| `sensor.accel.i2cErrors`, `fifoOverruns` | Zähler seit dem Start, für die Fehlersuche |
| `led.effect` | `none` \| `boot` \| `record` (laufender Lichteffekt, 04 §6.6; seit FW 0.5.0) |
| `session.lastPull` | `null`, wenn noch kein Zug abgeschlossen. Seit FW 0.5.0 zusätzlich `seq` (Zugnummer) und `record` (`true`, wenn dieser Zug Platz 1 übernommen und einen früheren Bestwert geschlagen hat; der erste Zug einer Sitzung zählt nicht) |
| `system.clients` | Anzahl verbundener WLAN-Stationen laut WLAN-Treiber; nur aufnehmen, wenn in B3 zuverlässig verfügbar, sonst Feld weglassen (WEB-08) |

Freier Heap und Signalstärke werden **nicht** ausgeliefert (keine sinnvolle Interpretation für Nutzer, Lastenheft Screen 7).

## 4. `GET /api/leaderboard`

Wird vom Client nur abgerufen, wenn sich `session.lbVersion` im Status ändert, beim Öffnen des Leaderboard-Screens und nach einem Reset.

### Response 200

```json
{
  "ok": true,
  "lbVersion": 9,
  "uptimeMs": 734512,
  "pullCount": 12,
  "entries": [
    { "rank": 1, "player": "Sam",  "durationMs": 7340, "endedAtMs": 512300, "truncated": false },
    { "rank": 2, "player": "Alex", "durationMs": 4710, "endedAtMs": 702001, "truncated": false }
  ]
}
```

- `entries`: 0–5 Einträge, serverseitig sortiert (Dauer absteigend, bei Gleichstand früher beendet zuerst).
- `recent` (seit FW 0.5.0): die letzten 12 gewerteten Züge, ältester zuerst, je `{player, durationMs, endedAtMs, truncated}`; Diagramm „Verlauf des Abends“. Diagnosezüge fehlen.
- `totalMs` (seit FW 0.5.0): Summe aller gewerteten Zugdauern seit Start bzw. Reset; Durchschnitt = `totalMs / pullCount`. Reset der Rangliste leert auch `recent` und `totalMs`.
- `uptimeMs` erlaubt dem Client, den Sitzungszeitpunkt relativ darzustellen („vor 3 min“) und optional eine ungefähre Uhrzeit aus der Uhr des Smartphones zu berechnen (D-22).

## 5. `POST /api/config`

Teil-Update der Konfiguration **oder** Reset eines Bereichs.

### 5.1 Request: Teil-Update

Beliebige Teilmenge (mindestens ein Feld):

```json
{
  "mode": "steady",
  "brightness": 80,
  "steadyColor": { "r": 0, "g": 120, "b": 255 },
  "yellowMs": 2500,
  "redMs": 5000,
  "tailMs": 1200,
  "diagnostic": false,
  "idleGlow": true,
  "thresholdPct": 250,
  "sensorAxes": "all"
}
```

| Feld | Typ | Bereich | Zusatzregel |
|---|---|---|---|
| `mode` | String | `smart`, `steady`, `off` | – |
| `brightness` | Integer | 0–255 | – |
| `steadyColor` | Objekt `{r,g,b}` | je 0–255, alle drei Pflicht | – |
| `yellowMs` | Integer | 500–30.000, Vielfaches von 100 | – |
| `redMs` | Integer | 600–60.000, Vielfaches von 100 | `redMs ≥ yellowMs + 100`, geprüft mit den **resultierenden** Werten (Patch + aktueller Zustand) |
| `tailMs` | Integer | 200–5.000, Vielfaches von 50 | – |
| `diagnostic` | Boolean | – | – |
| `idleGlow` | Boolean | – | Bereitschaftsglimmen im Smart-Modus |
| `thresholdPct` | Integer | 150–4.000, Vielfaches von 10 | Auslöseschwelle des LIS2DW12 in Prozent der Ruhe (Standard 400 = 4 ×; seit FW 0.5.1, vorher 150–800, Standard 200); beim SW-420 ohne Wirkung. Die Web-App bietet 30 Stufen mit je ca. 10 % Abstand an |
| `sensorAxes` | String | `vertical`, `all` | `vertical`: nur senkrecht zur Lage (rauschärmer), `all`: Betrag aller drei Achsen. Ein Wechsel misst die Ruhe neu |

Bereiche siehe D-09.

### 5.2 Request: Reset

```json
{ "reset": "lighting" }
```

| `reset` | setzt zurück |
|---|---|
| `lighting` | `mode`, `brightness`, `steadyColor`, `idleGlow` |
| `gradient` | `yellowMs`, `redMs` |
| `sensor` | `tailMs`, `diagnostic`, `thresholdPct`, `sensorAxes` |
| `all` | gesamte Konfiguration (nicht Spielername, nicht Rangliste) |

`reset` darf nicht mit anderen Feldern kombiniert werden (400 `validation_failed`).

### 5.3 Response 200

```json
{ "ok": true, "configVersion": 5, "config": { "...": "vollständige Konfiguration wie in /api/status" } }
```

Wirkung: sofort im RAM; LED-Ausgabe spätestens im nächsten Schleifendurchlauf; ein laufender Zug wird nicht beeinflusst (außer `tailMs`, das sofort für die Endeerkennung gilt).

### 5.4 Fehlerbeispiele

| Anfrage | Antwort |
|---|---|
| `{"redMs": 2000}` bei `yellowMs = 3000` | 400 `validation_failed`, `field: "redMs"` |
| `{"brightness": 300}` | 400 `out_of_range`, `field: "brightness"` |
| `{"brightness": "hoch"}` | 400 `invalid_type` |
| `{"colour": {...}}` | 400 `unknown_field`, `field: "colour"` |
| `{}` | 400 `empty_patch` |
| `{"reset": "all", "mode": "off"}` | 400 `validation_failed` |

## 6. `POST /api/name`

### Request

```json
{ "name": "Alex" }
```

Regeln (04 `utf8_util`):
1. `name` muss ein String sein (`null` wird wie `""` behandelt).
2. Gültiges UTF-8 (keine Überlangkodierung, keine Surrogate, ≤ U+10FFFF), sonst 400 `invalid_name`.
3. Führende/abschließende Leerzeichen werden entfernt.
4. Steuerzeichen U+0000–U+001F und U+007F → 400 `invalid_name`.
5. Mehr als 24 Codepoints → 400 `invalid_name` (kein stilles Abschneiden).
6. Leer nach Trim → gespeichert wird „Unbekannt“, Antwort mit `"normalized": true`.

Der Name gilt für den **nächsten** Zugbeginn; ein laufender Zug behält seinen Namen.

### Response 200

```json
{ "ok": true, "player": "Alex", "normalized": false, "appliesFromNextPull": true }
```

`appliesFromNextPull` ist `true`, wenn gerade ein Zug läuft (UI-Hinweis), sonst `false`.

## 7. `POST /api/leaderboard/reset`

### Request

```json
{ "confirm": true }
```

Fehlt `confirm` oder ist es nicht `true` → 400 `confirmation_required`.

### Wirkung

- Leert alle Einträge, setzt `pullCount` auf 0 (D-11), erhöht `lbVersion`.
- `lastPull` bleibt erhalten (Dashboard-Anzeige), ein laufender Zug läuft weiter und wird nach Abschluss normal eingetragen.
- Konfiguration und Spielername bleiben unverändert.

### Response 200

```json
{ "ok": true, "lbVersion": 10, "pullCount": 0 }
```

## 7a. `POST /api/sensor/calibrate`

Misst die Ruhe des LIS2DW12 neu (3 s). Ein laufender Zug endet nach der Nachlaufzeit, weil der Pegel während der Messung als ruhig gilt.

### Request

```json
{}
```

Body muss ein leeres JSON-Objekt sein (Content-Type `application/json`, wie alle POSTs; schützt vor Formular-POSTs fremder Seiten). Weitere Felder → 400 `unknown_field`. Ohne LIS2DW12 → 409 `not_available`.

### Response 200

```json
{ "ok": true, "calibrationMs": 3000 }
```

## 7b. `GET /api/live` (ab FW 0.6.0)

Schlanker Live-Zustand für das Minispiel „Rauchvogel“ (Mehr → Spiel). Gleiche Host- und Methodenprüfung wie alle anderen Endpunkte.

### Response 200

```json
{ "ok": true, "active": true, "level": 1.84, "pull": true, "seq": 17 }
```

| Feld | Bedeutung |
|---|---|
| `active` | Blubbern liegt **jetzt** über der Schwelle (LIS2DW12: Pegel > Schwelle, hält bis 75 %; SW-420: Pegel des Eingangs). Ohne Nachlaufzeit, darum sinkt der Vogel sofort nach dem Zug. |
| `level` | Pegel / Schwelle (1,0 = genau auf der Schwelle), `null` mit SW-420 oder ohne Sensor |
| `pull` | Zug läuft (wie `pull.active` in `/api/status`, mit Nachlaufzeit) |
| `seq` | Zugzähler wie `pull.seq` |

## 8. Polling-Strategie des Clients

| Daten | Quelle | Intervall |
|---|---|---|
| Live-Status | `GET /api/status` | 250 ms (Client-Konstante, im System-Screen auf 250/500/1000 ms umschaltbar, gilt nur bis zum Neuladen der Seite) |
| Spiel | `GET /api/live` | 80 ms, nur solange der Spiel-Screen sichtbar ist |
| Rangliste | `GET /api/leaderboard` | bei Änderung von `lbVersion` |
| Hintergrund | – | Polling pausiert, wenn `document.visibilityState = "hidden"` |
| Timeout | – | Anfrage abbrechen nach 1.500 ms; 2 Fehlschläge in Folge → Zustand „Verbindung verloren“, Wiederholung mit Backoff 1 s → 2 s → 4 s (max. 5 s) |

Lastabschätzung: 4 Clients × 4 Anfragen/s × ≈ 1 KB ≈ 16 KB/s – für den ESP32-C3 unkritisch, wird in T-LONG-01 bestätigt. Seit FW 0.5.0 lässt der Zugangspunkt bis zu 8 Geräte zu (vorher Arduino-Standard 4); meldet `system.clients` 5 oder mehr, fragt die Web-App höchstens alle 500 ms ab und zählt die Zugzeit dazwischen selbst weiter.

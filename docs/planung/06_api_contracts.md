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
| 400/409 | `invalid_id`, `name_taken`, `full`, `color_taken`, `busy`, `too_few_players`, `round_open`, `stale`, `no_jokers`, `invalid_card`, `cards_full` | nur Shisha-Roulette, siehe §7c.6 |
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
    "effect": "rainbow",
    "effectSpeed": 50,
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
  "roulette": { "rv": 41, "state": "ready", "asleep": false, "players": 3, "seq": 6, "winner": null },
  "duel": { "dv": 12, "state": "ready", "asleep": false, "side": 1 },
  "vote": { "vv": 7, "state": "voting", "asleep": false, "players": 4, "round": 3, "votes": 2, "voters": 3 },
  "feel": { "fv": 12, "state": "guess", "asleep": false, "players": 3, "round": 4, "seer": 2 },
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
| `led.effect` | `none` \| `boot` \| `record` (laufender Lichteffekt, 04 §6.6; seit FW 0.5.0) \| `roulette` (seit FW 0.7.0: der Ring zeigt gerade das Shisha-Roulette, §7c) \| `duel` (seit FW 0.8.0: Wolken-Duell, §7d) \| `vote` (seit FW 0.9.0: Wer würde eher?, §7e) \| `feel` (seit FW 0.10.0: Bauchgefühl, §7f) \| `ambient` (seit FW 0.11.0: Modus Effekte; dann enthält `led.t` die Effektzeit in ms, mit der die Vorschau im Takt bleibt) |
| `roulette` | Kurzfassung des Shisha-Roulettes (seit FW 0.7.0, §7c): `rv` Änderungszähler, `state` `off` \| `ready` \| `spinning` \| `result`, `asleep`, `players` (Anzahl), `seq` letzte Runde, `winner` Spieler-ID während `spinning`/`result`, sonst `null`. Ändert sich `rv`, lädt der Client `GET /api/roulette` |
| `duel` | Kurzfassung des Wolken-Duells (seit FW 0.8.0, §7d): `dv` Änderungszähler, `state` `off` \| `ready` \| `pulling` \| `scored` \| `over`, `asleep`, `side` (0 = links/A, 1 = rechts/B, wer dran ist). Ändert sich `dv`, lädt der Client `GET /api/duel` |
| `vote` | Kurzfassung von „Wer würde eher?“ (seit FW 0.9.0, §7e): `vv` Änderungszähler, `state` `off` \| `lobby` \| `voting` \| `reveal` \| `result`, `asleep`, `players`, `round`, `votes` (abgegeben), `voters` (Spieler mit Handy). Ändert sich `vv`, lädt der Client `GET /api/vote?id=…` |
| `feel` | Kurzfassung von „Bauchgefühl“ (seit FW 0.10.0, §7f): `fv` Änderungszähler, `state` `off` \| `lobby` \| `guess` \| `locked` \| `reveal` \| `result` \| `over`, `asleep`, `players`, `round`, `seer` (uid des Hellsehers oder `null`). Ändert sich `fv`, lädt der Client `GET /api/feel?id=…` |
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
  "effect": "fireworks",
  "effectSpeed": 50,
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
| `mode` | String | `smart`, `steady`, `effect` (ab FW 0.11.0), `off` | – |
| `effect` | String | `rainbow`, `fireworks`, `balls`, `fire`, `ocean`, `sparkle`, `meteor`, `chase`, `breathe`, `colorloop` | Dauereffekt im Modus `effect` (Standard `rainbow`). `sparkle`, `meteor`, `chase` und `breathe` nutzen `steadyColor` |
| `effectSpeed` | Integer | 1–100 | Tempo: 50 = normal (Standard), 25 = halb, 75 = doppelt, 100 = vierfach |
| `brightness` | Integer | 0–255 | – |
| `steadyColor` | Objekt `{r,g,b}` | je 0–255, alle drei Pflicht | – |
| `yellowMs` | Integer | 500–30.000, Vielfaches von 100 | – |
| `redMs` | Integer | 600–60.000, Vielfaches von 100 | `redMs ≥ yellowMs + 100`, geprüft mit den **resultierenden** Werten (Patch + aktueller Zustand) |
| `tailMs` | Integer | 200–5.000, Vielfaches von 50 | – |
| `diagnostic` | Boolean | – | – |
| `idleGlow` | Boolean | – | Bereitschaftsglimmen im Smart-Modus: ganzer Ring pulsiert sehr langsam (seit FW 0.11.0, vorher eine LED); `led.glowLevel` meldet den Pegel |
| `thresholdPct` | Integer | 150–4.000, Vielfaches von 10 | Auslöseschwelle des LIS2DW12 in Prozent der Ruhe (Standard 400 = 4 ×; seit FW 0.5.1, vorher 150–800, Standard 200); beim SW-420 ohne Wirkung. Die Web-App bietet 30 Stufen mit je ca. 10 % Abstand an |
| `sensorAxes` | String | `vertical`, `all` | `vertical`: nur senkrecht zur Lage (rauschärmer), `all`: Betrag aller drei Achsen. Ein Wechsel misst die Ruhe neu |

Bereiche siehe D-09.

### 5.2 Request: Reset

```json
{ "reset": "lighting" }
```

| `reset` | setzt zurück |
|---|---|
| `lighting` | `mode`, `brightness`, `steadyColor`, `idleGlow`, `effect`, `effectSpeed` |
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

## 7c. Shisha-Roulette (ab FW 0.7.0)

Geselliges Minispiel für bis zu 8 Leute (Web-App: Mehr → Spiele → Shisha-Roulette). Der LED-Ring wird zum Glücksrad: jede Person bekommt ein farbiges Segment, ein Lichtpunkt läuft herum und bleibt bei der Person stehen, die eine Aufgabe von der Karte auf den Handys macht. Das Rad startet per **Zug an der Shisha** (egal an welchem Schlauch) oder per **Drehen** in der App. Gleiche Host- und Methodenprüfung wie alle anderen Endpunkte; Bodys wie in §1 (JSON, max. 512 Byte, unbekannte Felder → 400).

### 7c.1 Ablauf und Zustände

| `state` | Bedeutung | Ring |
|---|---|---|
| `off` | kein Spiel (keine Spieler) | normales Licht |
| `ready` | ≥ 1 Spieler, wartet aufs Drehen | Segmente gedimmt, ein Lichtschein kreist (ab 2 Spielern mit `pullSpin`), neue Spieler blinken 1,5 s; ein laufender Zug hat Vorrang (Ampel/Smart-Licht) |
| `spinning` | Lichtpunkt läuft 4,8–6,3 s, 3–4 Runden, bremst kubisch ab | Lichtpunkt über den Segmenten |
| `result` | Gewinner steht fest, Karte offen bis `done`/`joker` | Segment blinkt 1,5 s, dann Lauflicht und Atmen in der Gewinnerfarbe |

- Der Gewinner wird **beim Start** gezogen. Mit `fair = true` zählt jede Person mit Gewicht `1 + min(Runden seit dem letzten Mal, 4)`, sonst alle gleich. Wer gerade dran war, hat damit die kleinste Chance, ist aber nicht ausgeschlossen.
- Ein Zug startet das Rad nur im Zustand `ready`, mit `pullSpin = true`, ≥ 2 Spielern und nicht im Schlaf. Der Zug selbst zählt normal für Rangliste und Ampel.
- **Schlaf:** 15 min ohne Aktion → `asleep = true`, der Ring zeigt wieder das normale Licht, Züge drehen nicht. Jede Aktion vom Handy (auch `wake`) weckt.
- `seq` zählt die Runden; `done` und `joker` müssen die aktuelle `seq` nennen, sonst 409 `stale` (zwei Handys tippen gleichzeitig).
- Der Lichteffekt beim Rekord (§3 `led.effect = record`) entfällt, solange das Roulette den Ring hat.
- Spieler, Statistik und Einstellungen liegen nur im RAM. Ein Neustart beendet das Spiel. Die eigenen Karten bleiben bis zum Neustart erhalten, auch nach `end`.

### 7c.2 `GET /api/roulette`

```json
{
  "ok": true,
  "rv": 41,
  "state": "result",
  "asleep": false,
  "sleepInMs": 897000,
  "maxPlayers": 8,
  "players": [
    { "id": "k3j9x0ab", "name": "Mia", "color": 7, "guest": false, "picks": 2, "done": 1, "jokersUsed": 0, "first": 0, "count": 8 },
    { "id": "p0q1r2s3", "name": "Tom", "color": 3, "guest": false, "picks": 1, "done": 1, "jokersUsed": 1, "first": 8, "count": 8 },
    { "id": "z9y8x7w6", "name": "Jonas", "color": 0, "guest": true, "picks": 3, "done": 2, "jokersUsed": 0, "first": 16, "count": 8 }
  ],
  "spin": { "seq": 6, "by": "pull", "elapsedMs": 7400, "durationMs": 5210, "fromLed": 13, "toLed": 19, "turns": 3, "winner": "z9y8x7w6" },
  "resultMs": 2190,
  "ballLed": 19,
  "card": { "no": 7, "seed": 2864019377 },
  "settings": { "pullSpin": true, "fair": true, "jokers": 1, "cats": 127 },
  "cv": 3,
  "cardCount": 2
}
```

| Feld | Regel |
|---|---|
| `players[].id` | 8 Zeichen `[0-9a-z]`, vom Handy erzeugt und dort gespeichert (localStorage). Gäste ohne Handy bekommen eine eigene ID vom Handy, das sie anlegt |
| `players[].color` | Palette 0–7: Rot, Orange, Gelb, Grün, Türkis, Blau, Lila, Pink. Ohne Wunsch vergibt die Firmware in der Reihenfolge 0, 5, 3, 2, 6, 4, 1, 7 |
| `players[].first`, `count` | Segment auf dem Ring: LEDs `first … first+count−1`, Segment *i* = `[i·24/n, (i+1)·24/n)` in Beitrittsreihenfolge |
| `players[].picks`, `done`, `jokersUsed` | wie oft dran, wie oft „Erledigt“, verbrauchte Joker |
| `spin` | letzte Runde, `null` vor der ersten. Position des Lichtpunkts bei `x = elapsedMs / durationMs`: `fromLed + (turns·24 + (toLed − fromLed) mod 24) · (1 − (1 − x)³)`; damit zeichnen alle Handys dasselbe Bild wie der Ring |
| `resultMs` | Zeit seit Ende der Drehung (nur `result`, sonst 0) |
| `ballLed` | wo der Lichtpunkt zuletzt stand (Start der nächsten Drehung) |
| `card.no`, `card.seed` | Kartenwahl auf den Handys: alle Handys mischen den gefilterten Stapel mit demselben `seed` und nehmen Karte Nummer `no`. `no` steigt bei jeder Drehung und jedem Joker. Die Kartentexte liegen in der Web-App, nicht in der Firmware |
| `settings.cats` | Bitmaske der Kartenarten: Bit 0 Lustig, 1 Gespräch, 2 Musik, 3 Alle zusammen, 4 Geheimauftrag, 5 Shisha, 6 eigene Karten |
| `cv`, `cardCount` | Version und Anzahl der eigenen Karten (§7c.5) |

### 7c.3 `POST /api/roulette/join`

Beitreten, oder mit derselben `id` Namen/Farbe ändern. Antwort: der volle Zustand wie §7c.2.

```json
{ "id": "k3j9x0ab", "name": "Mia", "guest": false, "color": 7 }
```

| Feld | Regel |
|---|---|
| `id` | Pflicht, 8 Zeichen `[0-9a-z]` → sonst 400 `invalid_id` |
| `name` | Pflicht, 1–24 Zeichen, gültiges UTF-8, keine Steuerzeichen → sonst 400 `invalid_name`. Innerhalb der Runde eindeutig (Groß-/Kleinschreibung egal) → sonst 409 `name_taken` |
| `guest` | optional, `true` für Mitspieler ohne Handy (Joker-Knopf dann auf allen Handys) |
| `color` | optional, 0–7 (400 `out_of_range`); belegt → 409 `color_taken`. Fehlt sie, behält ein bestehender Spieler seine Farbe |

Weitere Fehler: 409 `full` (schon 8 Spieler), 409 `busy` (neue Spieler nicht, solange das Rad dreht; Umbenennen geht).

### 7c.4 `POST /api/roulette/leave` und `POST /api/roulette/action`

`leave`: `{ "id": "k3j9x0ab" }` entfernt den Spieler (auch andere, z. B. Gäste). Unbekannte ID → 200 ohne Wirkung. Während der Drehung 409 `busy`. Geht die Person, die gerade dran ist, endet die Runde (`ready`). Geht der letzte Spieler, ist das Spiel aus (`off`).

`action`: `{ "action": "spin" | "done" | "joker" | "wake" | "end", "seq": 6, "confirm": true }`

| Aktion | Wirkung | Fehler |
|---|---|---|
| `spin` | Rad drehen (wie ein Zug, aber auch mit `pullSpin = false` und im Schlaf) | 409 `too_few_players` (< 2), `busy` (dreht schon), `round_open` (Karte noch offen) |
| `done` | Aufgabe erledigt, zurück zu `ready`; braucht `seq` | 409 `stale` (auch wenn keine Karte offen ist) |
| `joker` | neue Karte für dieselbe Person (`card.no + 1`), höchstens `settings.jokers` pro Person und Spiel; braucht `seq` | 409 `stale`, `no_jokers` |
| `wake` | Schlaf beenden, Zähler neu starten | – |
| `end` | Spiel beenden: alle Spieler und Statistiken weg, Ring normal. Braucht `"confirm": true` | 400 `confirmation_required` |

Unbekannte Aktion → 400 `out_of_range`, fehlende `seq` → 400 `invalid_type`. Antwort jeweils der volle Zustand (§7c.2).

### 7c.5 `POST /api/roulette/settings` und `/api/roulette/cards`

`settings` ist ein Teil-Update: `{ "pullSpin": true, "fair": true, "jokers": 1, "cats": 127 }`. `jokers` 0–3, `cats` 1–65535 (mindestens eine Kartenart), sonst 400 `out_of_range`. Leeres Objekt → 400 `empty_patch`. Gilt sofort für alle Handys.

`cards` verwaltet eigene Karten (für alle in der Runde sichtbar, Kategorie „Eigene Karten“):

- `GET` → `{ "ok": true, "cv": 3, "max": 20, "cards": [ { "id": 2, "text": "…" } ] }`
- `POST { "add": "Text" }` → 3–100 Zeichen, keine Steuerzeichen (400 `invalid_card`), höchstens 20 (409 `cards_full`)
- `POST { "remove": 2 }` → unbekannte ID ohne Wirkung

Genau ein Feld pro POST (sonst 400 `validation_failed`). Antwort jeweils die Liste wie bei `GET`.

### 7c.6 Fehlercodes des Roulettes

| HTTP | `code` | Bedeutung |
|---|---|---|
| 400 | `invalid_id` | Spieler-ID fehlt oder nicht 8 Zeichen `[0-9a-z]` |
| 400 | `invalid_card` | eigene Karte zu kurz, zu lang oder mit Steuerzeichen |
| 409 | `name_taken` | Name schon in der Runde |
| 409 | `full` | 8 Spieler |
| 409 | `color_taken` | Farbe belegt |
| 409 | `busy` | Rad dreht gerade |
| 409 | `too_few_players` | weniger als 2 Spieler |
| 409 | `round_open` | Karte noch offen (erst `done` oder `joker`) |
| 409 | `stale` | `seq` ist nicht die aktuelle Runde |
| 409 | `no_jokers` | Joker aufgebraucht |
| 409 | `cards_full` | 20 eigene Karten |

## 7d. Wolken-Duell (ab FW 0.8.0)

Zwei Spieler, ein Sensor: Der LIS2DW12 hört nur, **dass** gezogen wird, nicht aus welchem Schlauch. Darum ziehen die beiden **abwechselnd**; Ring und Handys zeigen in der Spielerfarbe, wer dran ist. Jede Runde gibt eine Zielzeit vor (1,5 / 2 / 2,5 / 3 s, zufällig, für beide gleich). Gewertet wird nur die Abweichung: ≤ 0,2 s → 3 Schritte, ≤ 0,45 s → 2, ≤ 0,8 s → 1, sonst 0. Zu lang zählt wie zu kurz, belohnt wird nie Dauer, Stärke oder Anzahl. Der Zug schiebt die Wolke (weißes Licht oben am Ring) um so viele LEDs zur eigenen Heimat (A links = LED 18, B rechts = LED 6). Wer anfängt, wechselt jede Runde. Erreicht die Wolke am Ende einer Runde eine Heimat (6 Schritte), ist das Duell vorbei, sonst nach 3/5/7 Runden; bei Gleichstand bis zu 2 Entscheidungsrunden, dann unentschieden. Gemessen wird vom (zurückdatierten) Zugbeginn bis zum letzten Impuls, ohne Nachlaufzeit; beim LIS2DW12 abzüglich 250 ms Verzögerung am Zugende (`DUEL_ACCEL_END_LAG_MS`, am Gerät nachmessen).

Roulette und Duell schließen sich aus: `start` bei laufendem Roulette und ein neuer Roulette-Beitritt bei laufendem Duell → 409 `other_game`. Während das Duell den Ring hat, gibt es keinen Rekord-Effekt. 15 min ohne Zug → Schlaf wie beim Roulette.

### 7d.1 `GET /api/duel`

```json
{ "ok": true, "dv": 12, "state": "scored", "asleep": false, "sleepInMs": 897000, "stateMs": 1200, "pullMs": 0,
  "rounds": 5, "round": 2, "side": 1, "targetMs": 2500, "showMs": 1000, "scoreMs": 4500, "pos": -1, "win": 6,
  "winner": null,
  "players": [ { "name": "Mia", "color": 0, "points": 3, "hits": 1 }, { "name": "Tom", "color": 5, "points": 4, "hits": 1 } ],
  "turns": [ [0, 1, 2000, 1950, 3], [1, 1, 2000, 2380, 2], [1, 2, 2500, 2540, 3] ] }
```

`turns`: je Zug `[Seite, Runde, Ziel ms, gezogen ms, Punkte]`. `pos` > 0: Wolke Richtung A. `winner` nur in `over`: 0, 1 oder −1 (unentschieden). `pullMs` nur in `pulling`. Farben = Palette des Roulettes (§7c).

### 7d.2 `POST /api/duel/action`

| Body | Wirkung |
|---|---|
| `{"action": "start", "a": "Mia", "b": "Tom", "colorA": 0, "colorB": 5, "rounds": 5}` | neues Duell (auch über ein laufendes). Farben optional (Standard Rot/Blau), `rounds` 3–7 (Standard 5) |
| `{"action": "rematch"}` | nur in `over`: gleiche Spieler, die andere Seite fängt an |
| `{"action": "redo", "turn": 3}` | nur in `scored`: letzten Zug (Nummer = Länge von `turns`) streichen, dieselbe Person noch mal |
| `{"action": "wake"}` | aus dem Schlaf holen |
| `{"action": "end", "confirm": true}` | Duell beenden |

Fehler: 400 `invalid_name`, `out_of_range`, `confirmation_required`; 409 `name_taken`, `color_taken`, `not_over`, `no_duel`, `stale`, `other_game`. Antwort sonst wie `GET /api/duel`.

## 7e. Wer würde eher? (ab FW 0.9.0)

Gruppenspiel für 3 bis 8 Personen (mindestens 2 mit eigenem Handy). Jede Person hat eine Farbe und ein Segment am Ring (Palette wie beim Roulette). Spieler ohne Handy (`guest`) stehen zur Wahl, stimmen aber nicht ab. Die Fragen stehen in der Web-App (Katalog, Index = Fragennummer `q` < 1000, nur hinten anhängen) bzw. als eigene Fragen im Untersetzer (`q` = 1000 + id). Das Handy, das „Nächste Frage“ drückt, wählt `q`.

Ablauf: `lobby` → `voting` → `reveal` → `result` → `voting` … Beim Abstimmen zeigt der Ring nur, **wer** gestimmt hat. Haben alle mit Handy gestimmt (`allIn`), läuft ein Trommelwirbel; ein Zugbeginn (Einstellung `pullReveal`) oder `reveal` löst sofort auf, sonst nach `autoMs` (6 s). Auflösung: `leadMs` dunkel, dann je Stimme `stepMs` (Reihenfolge `order` gemischt), dann `finaleMs` Sieger blinkt. Blöcke am Ring nach Stimmenanteil. Wertung beim Start der Auflösung: `wins` (meiste Stimmen, bei Gleichstand alle), `sense` (für einen Sieger gestimmt), `streak`/`best` (Serie), `unanimousCount`. Kein Wert hängt vom Ziehen ab. 15 min ohne Aktion → `asleep`.

Geheimhaltung: Spieler sind öffentlich nur über `uid` (1 … 255) bekannt. Die geheime 8-Zeichen-ID (dieselbe wie beim Roulette) braucht man zum Abstimmen; `GET /api/vote?id=…` liefert damit unter `me` die eigene `uid` und Stimme. Wer wen gewählt hat (`players[].for`), steht nur im Zustand `result` und nur mit Einstellung `open`.

| Endpunkt | Inhalt |
|---|---|
| `GET /api/vote[?id=…]` | voller Zustand: `vv`, `state`, `asleep`, `sleepInMs`, `stateMs`, `round`, `q`, `voters`, `votes`, `allIn`, `autoInMs`, `autoMs`, `leadMs`, `stepMs`, `finaleMs`, `by` (`button`\|`pull`\|`auto`), `top`, `unanimous`, `unanimousCount`, `me`, `players[]` (`uid`, `name`, `color`, `guest`, `voted`, `first`, `count`, `wins`, `sense`, `streak`, `best`, `tally`, ggf. `for`), `order[]` (uid je Stimme), `history[]` (`[q, Stimmen, Stimmen der Sieger, uid…]`, letzte 40), `settings` (`pullReveal`, `open`, `cats`), `qv`, `qCount` |
| `POST /api/vote/join` | `{"id", "name", "guest"?, "color"?}` wie beim Roulette; 409 `other_game`, solange Roulette oder Duell laufen (und umgekehrt) |
| `POST /api/vote/action` | `next` (`q`, `round`), `vote` (`id`, `for` = uid, `round`), `reveal` (`round`), `remove` (`uid`), `wake`, `end` (`confirm: true`). Optional `id`, damit die Antwort `me` enthält. `round` schützt gegen Doppeldruck (409 `stale`) |
| `POST /api/vote/settings` | Teil-Update `pullReveal`, `open`, `cats` (Bits der Fragenarten, ≥ 1) |
| `GET/POST /api/vote/questions` | eigene Fragen: `{"add": "Text"}` (3 … 100 Zeichen, höchstens 15) oder `{"remove": id}` |

Fehler: `too_few_players`, `not_player`, `guest`, `not_voting`, `few_votes`, `busy` (während der Auflösung kein Beitritt/Entfernen/keine neue Frage), `stale`, `invalid_question`, `questions_full`.

## 7f. Bauchgefühl (ab FW 0.10.0)

Kooperatives Schätzspiel ab 2 Personen (alle mit eigenem Handy, höchstens 8). Der Ring ist eine Skala: 21 LEDs von LED 14 (links unten) über LED 0 (oben, Mitte) bis LED 10 (rechts unten), Farbverlauf Blau → Rotorange; die 3 LEDs unten (11 … 13) zeigen die Farbe des Hellsehers. Mit `mirror` läuft die Skala andersherum. Karten (zwei Gegensätze) stehen in der Web-App (`q` < 1000, nur hinten anhängen) bzw. als eigene Karten im Untersetzer (`q` = 1000 + id, Text `links|rechts`).

Ablauf: `lobby` → `guess` → `locked` → `reveal` → `result` → `guess` … → `over` (nach `rounds` Runden) → `guess` (neue Partie). Je Runde ist reihum eine Person Hellseher (`seer`); das Ziel (`target`, 4 … 96) steht in `GET /api/feel?id=…` nur für sie, bis aufgelöst ist. Alle anderen schieben den Zeiger (`pos`, 0 … 100, Start 50) und loggen ein. Danach Trommelwirbel; ein Zugbeginn (`pullReveal`) oder `reveal` deckt sofort auf, sonst nach `autoMs` (6 s). Auflösung: `leadMs` Skala erlischt, dann je `zoneMs` die Zonen 2, 3, 4 Punkte, dann `finaleMs` Jubel (Volltreffer: Regenbogen) oder Daneben. Punkte nach Abstand Zeiger–Ziel: ≤ 3 → 4, ≤ 8 → 3, ≤ 13 → 2, sonst 0. Koop: alle sammeln `score[0]`, `best` ist der beste Gruppenwert für die aktuelle Rundenzahl. Team-Modus (`teams`): zwei Teams (`team` 0/1) wechseln sich ab, nur das Team des Hellsehers schiebt; nach dem Einloggen tippt das andere Team `side` (0 = Ziel links vom Zeiger, 1 = rechts) und bekommt 1 Punkt, wenn es stimmt und kein Volltreffer war. Kein Wert hängt vom Ziehen ab. 15 min ohne Aktion → `asleep`.

| Endpunkt | Inhalt |
|---|---|
| `GET /api/feel[?id=…]` | voller Zustand: `fv`, `state`, `asleep`, `sleepInMs`, `stateMs`, `round`, `turn`, `partie`, `q`, `enough`, `seer`, `seerTeam`, `pos`, `mover`, `clue`, `side`, `sideBy`, `ready`, `autoInMs`, `autoMs`, `leadMs`, `zoneMs`, `finaleMs`, `by`, `points`, `sidePts`, `score` (`[A, B]`), `best`, `newBest`, `maxScore`, `me` (`uid`, `seer`), `target` (Hellseher bzw. nach der Auflösung), `players[]` (`uid`, `name`, `color`, `team`, `first`, `count`, `seer` = Punkte als Hellseher, `bulls`, `turns`), `history[]` (`[q, Ziel, Zeiger, Punkte, uid Hellseher, Team, Tipp, Tipp-Punkt, Hinweis]`, laufende Partie), `settings` (`pullReveal`, `mirror`, `teams`, `rounds`, `cats`), `cv`, `cardCount` |
| `POST /api/feel/join` | `{"id", "name", "color"?, "team"?}`; Teamwechsel nur zwischen den Runden (409 `busy`); 409 `other_game`, solange ein anderes Spiel läuft (und umgekehrt) |
| `POST /api/feel/action` | `next` (`q`, `round`), `card` (`id`, `q`, `round`; nur Hellseher, Ziel bleibt), `clue` (`id`, `text` ≤ 40 Zeichen, `round`; nur Hellseher), `move` (`id`, `pos`, `round`), `lock`/`unlock` (`id`, `round`), `side` (`id`, `side`, `round`), `reveal` (`round`), `remove` (`uid`), `wake`, `end` (`confirm: true`) |
| `POST /api/feel/settings` | Teil-Update `pullReveal`, `mirror`, `teams` (nur zwischen den Partien, sonst 409 `busy`), `rounds` (3 … 15), `cats` (≥ 1) |
| `GET/POST /api/feel/cards` | eigene Karten: `{"add": "links|rechts"}` (je Seite 1 … 30 Zeichen, höchstens 15) oder `{"remove": id}` |

Fehler: `too_few_players`, `not_player`, `psychic` (Hellseher schiebt nicht), `not_psychic`, `wrong_team`, `wrong_state`, `no_side`, `busy`, `stale`, `invalid_card`, `cards_full`, `invalid_clue`.

## 8. Polling-Strategie des Clients

| Daten | Quelle | Intervall |
|---|---|---|
| Live-Status | `GET /api/status` | 250 ms (Client-Konstante, im System-Screen auf 250/500/1000 ms umschaltbar, gilt nur bis zum Neuladen der Seite) |
| Spiel | `GET /api/live` | 80 ms, nur solange der Spiel-Screen sichtbar ist |
| Rangliste | `GET /api/leaderboard` | bei Änderung von `lbVersion` |
| Shisha-Roulette | `GET /api/roulette` | bei Änderung von `roulette.rv` in `/api/status`; die Animation rechnet das Handy selbst (§7c.2 `spin`) |
| Eigene Karten | `GET /api/roulette/cards` | bei Änderung von `cv` in `/api/roulette` |
| Wolken-Duell | `GET /api/duel` | bei Änderung von `duel.dv` in `/api/status`; das Mitzählen der ersten Sekunde rechnet das Handy selbst (`pullMs`) |
| Hintergrund | – | Polling pausiert, wenn `document.visibilityState = "hidden"` |
| Timeout | – | Anfrage abbrechen nach 1.500 ms; 2 Fehlschläge in Folge → Zustand „Verbindung verloren“, Wiederholung mit Backoff 1 s → 2 s → 4 s (max. 5 s) |

Lastabschätzung: 4 Clients × 4 Anfragen/s × ≈ 1 KB ≈ 16 KB/s – für den ESP32-C3 unkritisch, wird in T-LONG-01 bestätigt. Seit FW 0.5.0 lässt der Zugangspunkt bis zu 8 Geräte zu (vorher Arduino-Standard 4); meldet `system.clients` 5 oder mehr, fragt die Web-App höchstens alle 500 ms ab und zählt die Zugzeit dazwischen selbst weiter.

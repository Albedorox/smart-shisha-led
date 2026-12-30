# Host-Emulator der Firmware

Läuft die **echte** Firmware aus `ShishaLed/` (Sketch, Web-API, Roulette, Zugerkennung, LED-Logik) als Programm am PC. Damit lässt sich die Web-App ohne Untersetzer mit mehreren Browserfenstern ausprobieren, z. B. das Shisha-Roulette mit drei „Handys“.

```sh
test/emulator/build.sh                       # braucht g++ und curl
test/emulator/build/shishaled_emu 8080       # dann http://127.0.0.1:8080 öffnen
python3 test/emulator/api_test_roulette.py   # Vertragstest der Roulette-API (frisch gestarteter Emulator)
python3 test/emulator/api_test_duel.py      # Vertragstest der Duell-API (frisch gestarteter Emulator)
python3 test/emulator/api_test_vote.py      # Vertragstest von „Wer würde eher?“ (frisch gestarteter Emulator)
python3 test/emulator/api_test_effects.py   # Vertragstest des Modus „Effekte“ (frisch gestarteter Emulator)
python3 test/emulator/api_test_feel.py      # Vertragstest von „Bauchgefühl“ (frisch gestarteter Emulator)
```

| Was | Wie im Emulator |
|---|---|
| WLAN, Host-Prüfung | entfällt bzw. Geräteadresse = `127.0.0.1:<Port>` |
| Sensor | kein LIS2DW12, die Firmware nutzt den SW-420-Pfad |
| Zug simulieren | `curl -X POST "http://127.0.0.1:8080/emu/pull?ms=3000"` |
| LED-Ring ansehen | `curl http://127.0.0.1:8080/emu/ring` (24 × RGB nach Helligkeit und Stromgrenze) |
| Anfragen | werden wie auf dem ESP32 nacheinander in `loop()` → `handleClient()` bearbeitet |

Die Stub-Header in `inc/` bilden nur das ab, was die Firmware benutzt. Ändert sich die Firmware (neue Arduino-Funktion), muss evtl. ein Stub ergänzt werden. Der Emulator ersetzt nicht den Test am echten Gerät: Zeitverhalten, WLAN und Speicher des ESP32-C3 sind anders. Die Firmware selbst baut nur die CI (`firmware.yml`).

// Kompilierkonstanten: Pins, Polarität, Grenzen, Standardwerte (04 §2.2, 01 §9)
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace app {

constexpr const char* FW_VERSION  = "0.11.0";
constexpr const char* DEVICE_NAME = "Smart Shisha LED-Untersetzer";
constexpr const char* AP_SSID     = "ShishaLed";  // offenes WLAN (Nutzer 2026-10-25, statt 06: Shisha-LED-Control)
// Optionales WLAN-Passwort (WPA2). Leer = offenes Netz wie entschieden; sonst 8 bis 63 Zeichen,
// dann kann nur noch verbinden, wer das Passwort kennt.
constexpr char AP_PASSWORD[] = "";
static_assert(sizeof(AP_PASSWORD) == 1 || (sizeof(AP_PASSWORD) >= 9 && sizeof(AP_PASSWORD) <= 64),
              "AP_PASSWORD muss leer sein oder 8 bis 63 Zeichen haben");

// Hardware (02 §2). SW-420 am echten Aufbau (2026-11-08): Ruhe LOW, Vibration HIGH → aktiv bei HIGH.
// Der SW-420 ist nur noch die Rückfallebene, wenn beim Start kein LIS2DW12 gefunden wird.
constexpr uint8_t PIN_SENSOR        = 0;
constexpr uint8_t PIN_LED           = 4;
constexpr bool    SENSOR_ACTIVE_LOW = false;

// Beschleunigungssensor LIS2DW12 an I²C (12_vibrationssensor_bewertung.md, Testsketch
// B0_Beschleunigung). SDO offen → Adresse 0x19, an GND → 0x18; beide werden gesucht.
constexpr uint8_t  PIN_SDA             = 6;
constexpr uint8_t  PIN_SCL             = 7;
constexpr uint32_t I2C_HZ              = 400000;
constexpr uint32_t ACCEL_POLL_MS       = 20;       // FIFO fasst 32 Werte = 80 ms Reserve
constexpr uint32_t ACCEL_LOST_MS       = 500;      // so lange keine Antwort → „Sensor weg“
constexpr uint32_t ACCEL_RETRY_MS      = 1000;     // dann jede Sekunde neu verbinden
constexpr float    ACCEL_FS_HZ         = 400.0f;   // High-Performance, Low-Noise, ±2 g
constexpr float    ACCEL_MG_PER_LSB    = 0.244f;   // 14 bit bei ±2 g
constexpr float    ACCEL_NOISE_UG_RTHZ = 90.0f;    // Datenblatt, nur zum Vergleich in der Anzeige

// Blubber-Erkennung (accel_detector.h). Fenster 100 ms = 40 Werte.
constexpr float    ACCEL_BAND_LO_HZ     = 20.0f;
constexpr float    ACCEL_BAND_HI_HZ     = 150.0f;
constexpr uint16_t ACCEL_WIN_SAMPLES    = 40;
constexpr uint32_t ACCEL_WIN_MS         = 100;
constexpr uint8_t  ACCEL_SMOOTH_WINDOWS = 5;      // Pegel gleitend über 0,5 s
constexpr uint16_t ACCEL_SETTLE_SAMPLES = 400;    // 1 s Einschwingen der Filter
constexpr uint8_t  ACCEL_CALIB_WINDOWS  = 30;     // 3 s Ruhemessung nach Start / auf Wunsch
constexpr uint8_t  ACCEL_REST_WINDOWS   = 100;    // Ruhepegel = Median der letzten 100 ruhigen Fenster
constexpr uint8_t  ACCEL_REST_UPDATE    = 10;     // Median jede Sekunde neu
constexpr uint8_t  ACCEL_ONSET_NEED     = 3;      // Zugbeginn: 3 …
constexpr uint8_t  ACCEL_ONSET_SPAN     = 4;      // … von 4 Fenstern über der Schwelle
constexpr float    ACCEL_HOLD_RATIO     = 0.75f;  // Zug hält, solange Pegel > 75 % der Schwelle
constexpr float    ACCEL_SHOCK_RATIO    = 50.0f;  // Stoß, startet keinen Zug: Fenster > 50 × Ruhe …
constexpr float    ACCEL_SHOCK_OVER_THR = 25.0f;  // … und > 25 × Schwelle (Feldtest: starke Züge bis 25 × Ruhe)
constexpr uint8_t  ACCEL_GUARD_WINDOWS  = 10;     // 1 s nach Zugende nicht in den Ruhepegel
constexpr uint16_t ACCEL_REBASE_WINDOWS = 600;    // 60 s ununterbrochen aktiv → Ruhepegel neu
constexpr uint8_t  ACCEL_REBASE_SPAN    = 30;     // … aus den letzten 3 s
constexpr float    ACCEL_REST_MIN_MG    = 0.05f;
constexpr float    ACCEL_GRAVITY_MIN_MG = 300.0f; // darunter keine brauchbare Lage
constexpr float    ACCEL_FLAT_MIN       = 0.85f;  // Z-Anteil der Schwerkraft, ab dem „flach“ gilt

// Wärme (Nutzer 2026-11-14: ESP-Chip im Leerlauf sehr warm). Der Zugangspunkt hält den Funk
// dauerhaft an; weniger Sendeleistung und Takt senken die Verlustleistung. 80 MHz ist das
// Minimum, mit dem das WLAN des ESP32-C3 läuft.
constexpr uint32_t CPU_FREQ_MHZ       = 80;
constexpr int8_t   WIFI_TX_POWER_QDBM = 34;   // 8,5 dBm in 0,25-dBm-Schritten (WIFI_POWER_8_5dBm)
// Der Arduino-Core lässt sonst nur 4 Geräte ins WLAN; bei einer Runde mit Freunden zu wenig.
// Der ESP32-C3 schafft bis 10, 8 lässt Reserve für Speicher und Webserver.
constexpr uint8_t  AP_MAX_CLIENTS     = 8;

// LEDs (CR-01, D-05)
constexpr uint16_t LED_COUNT            = 24;
constexpr uint16_t LED_MA_PER_CHANNEL   = 20;    // Annahme, nach M-05 anpassen
constexpr uint16_t LED_CURRENT_LIMIT_MA = 500;
// Bereitschaftsglimmen (D-30, Nutzer 2026-12-29: ganzer Ring atmet kaum merklich statt einer LED)
constexpr uint32_t GLOW_PERIOD_MS       = 16000; // einmal heller und wieder dunkler
constexpr uint32_t GLOW_FADE_IN_MS      = 3000;  // nach einem Zug weich aus dem Dunkeln
constexpr uint8_t  GLOW_PEAK_DIV        = 5;     // hellster Punkt = Helligkeit / 5 (64 → 12,8 von 255) …
constexpr uint8_t  GLOW_PEAK_MIN        = 4;     // … aber mindestens 4 und höchstens 24; dunkelster Punkt = Hälfte
constexpr uint8_t  GLOW_PEAK_MAX        = 24;
constexpr uint32_t LED_FRAME_MS         = 20;    // höchstens 50 Hz
constexpr uint32_t FADE_MS              = 1000;  // fest (D-10)
constexpr uint32_t BOOT_FX_MS           = 1600;  // Startanimation: grüner Komet, 1,5 Runden
constexpr uint32_t RECORD_FX_MS         = 4000;  // neuer Rekord: Regenbogen mit Funkeln (nur Smart)

// Sensor (04 §4)
constexpr uint32_t SENSOR_EVAL_MS  = 10;
constexpr uint32_t MAX_PULL_MS     = 60000;      // D-08
constexpr uint32_t MAX_ONSET_MS    = 1000;       // höchstens so weit wird ein Zugbeginn zurückdatiert
constexpr uint32_t STUCK_ACTIVE_MS = 5000;
constexpr uint32_t STUCK_CLEAR_MS  = 1000;
constexpr uint8_t  DIAG_WINDOW_S   = 10;

// Sitzung (01 §6)
constexpr uint8_t     LEADERBOARD_SIZE    = 5;
constexpr uint8_t     RECENT_SIZE         = 12;   // Verlauf der letzten Züge (Diagramm in der Web-App)
constexpr uint8_t     NAME_MAX_CODEPOINTS = 24;
constexpr size_t      NAME_BUF            = NAME_MAX_CODEPOINTS * 4 + 1;
constexpr const char* DEFAULT_NAME        = "Unbekannt";

// Shisha-Roulette (FW 0.7.0, roulette.h): Glücksrad auf dem Ring, Aufgaben-Karten auf den Handys
constexpr uint8_t  ROU_MAX_PLAYERS        = 8;     // eine Farbe je Spieler, mindestens 3 LEDs je Segment
constexpr uint8_t  ROU_ID_LEN             = 8;     // Spieler-ID, im Browser erzeugt: 8 Zeichen 0-9 a-z
constexpr uint32_t ROU_SPIN_MIN_MS        = 4800;  // Drehdauer 4,8 … 6,3 s, zufällig
constexpr uint32_t ROU_SPIN_VAR_MS        = 1500;
constexpr uint8_t  ROU_SPIN_MIN_TURNS     = 3;     // volle Runden vor dem Auslaufen (3 oder 4)
constexpr uint32_t ROU_JOIN_FX_MS         = 1500;  // neues Segment blinkt („das bist du“)
constexpr uint32_t ROU_SLEEP_MS           = 15UL * 60UL * 1000UL;  // ohne Aktion: Ring wieder normal
constexpr uint8_t  ROU_MAX_JOKERS         = 3;     // Joker je Spieler einstellbar 0 … 3
constexpr uint8_t  ROU_DEFAULT_JOKERS     = 1;
constexpr uint16_t ROU_DEFAULT_CATS       = 0x007F;  // Kartenkategorien (Bits, Bedeutung in der Web-App): alle 7
constexpr uint8_t  ROU_MAX_CARDS          = 20;    // eigene Aufgaben-Karten
constexpr uint8_t  ROU_CARD_MIN_CODEPOINTS = 3;
constexpr uint8_t  ROU_CARD_MAX_CODEPOINTS = 100;
constexpr size_t   ROU_CARD_BUF           = ROU_CARD_MAX_CODEPOINTS * 4 + 1;

// Wolken-Duell (FW 0.8.0, duel.h): zwei Spieler ziehen abwechselnd eine Zielzeit, Genauigkeit zählt
constexpr uint8_t  DUEL_WIN_STEPS       = 6;     // Wolke von der Mitte bis zur Heimat: 6 LEDs
constexpr uint8_t  DUEL_MIN_ROUNDS      = 3;
constexpr uint8_t  DUEL_MAX_ROUNDS      = 7;
constexpr uint8_t  DUEL_DEFAULT_ROUNDS  = 5;     // höchstens 5 kurze Züge je Spieler
constexpr uint8_t  DUEL_EXTRA_ROUNDS    = 2;     // Entscheidungsrunden bei Gleichstand
constexpr uint8_t  DUEL_MAX_TURNS       = (DUEL_MAX_ROUNDS + DUEL_EXTRA_ROUNDS) * 2;
constexpr uint16_t DUEL_TARGET_MIN_MS   = 1500;  // Zielzeit 1,5 / 2 / 2,5 / 3 s, je Runde zufällig
constexpr uint16_t DUEL_TARGET_STEP_MS  = 500;
constexpr uint8_t  DUEL_TARGET_STEPS    = 4;
constexpr uint32_t DUEL_SHOW_MS         = 1000;  // so lange zählt der Ring beim Ziehen mit, dann blind
constexpr uint16_t DUEL_HIT3_MS         = 200;   // Abweichung bis 0,2 s → 3 Punkte
constexpr uint16_t DUEL_HIT2_MS         = 450;   // bis 0,45 s → 2
constexpr uint16_t DUEL_HIT1_MS         = 800;   // bis 0,8 s → 1, darüber 0
constexpr uint32_t DUEL_SCORE_MS        = 4500;  // Ergebnis zeigen, dann ist der/die Nächste dran
constexpr uint32_t DUEL_PULL_TIMEOUT_MS = 70000; // Zug ohne Ende (Sensor verworfen) → wieder bereit
constexpr uint32_t DUEL_SLEEP_MS        = 15UL * 60UL * 1000UL;
// Der LIS2DW12 meldet das Zugende etwas zu spät (Pegel gleitend über 0,5 s). Grob ausgeglichen,
// am echten Untersetzer nachmessen; beide Spieler betrifft es gleich.
constexpr uint32_t DUEL_ACCEL_END_LAG_MS = 250;

// Wer würde eher? (FW 0.9.0, vote.h): alle stimmen geheim am Handy ab, der Ring löst auf
constexpr uint8_t  VOTE_MAX_PLAYERS     = 8;     // Farben wie beim Roulette
constexpr uint8_t  VOTE_MIN_PLAYERS     = 3;     // zur Wahl stehen mindestens 3 (auch ohne Handy)
constexpr uint8_t  VOTE_MIN_VOTERS      = 2;     // mindestens 2 Stimmen zum Auflösen
constexpr uint32_t VOTE_LEAD_MS         = 1200;  // Auflösung: Ring dunkel, Spannung
constexpr uint32_t VOTE_STEP_MS         = 700;   // … dann je Stimme ein Schritt
constexpr uint32_t VOTE_FINALE_MS       = 1800;  // … Sieger blinkt, danach Ergebnis
constexpr uint32_t VOTE_AUTO_MS         = 6000;  // alle haben abgestimmt: so lange Trommelwirbel, dann Auflösung
constexpr uint32_t VOTE_SLEEP_MS        = 15UL * 60UL * 1000UL;
constexpr uint8_t  VOTE_HISTORY         = 40;    // Rückblick: so viele Fragen merkt sich der Untersetzer
constexpr uint16_t VOTE_OWN_BASE        = 1000;  // Fragennummer: < 1000 Katalog der Web-App, ab 1000 eigene
constexpr uint16_t VOTE_Q_MAX           = 1999;
constexpr uint16_t VOTE_DEFAULT_CATS    = 0x007F;  // Fragenarten (Bits, Bedeutung in der Web-App): alle 7
constexpr uint8_t  VOTE_MAX_QUESTIONS   = 15;    // eigene Fragen
constexpr uint8_t  VOTE_Q_MIN_CODEPOINTS = 3;
constexpr uint8_t  VOTE_Q_MAX_CODEPOINTS = 100;
constexpr size_t   VOTE_Q_BUF           = VOTE_Q_MAX_CODEPOINTS * 4 + 1;

// Bauchgefühl (FW 0.10.0, feel.h): Ring = Skala zwischen zwei Gegensätzen, ein Hellseher kennt das Ziel
constexpr uint8_t  FEEL_MAX_PLAYERS     = 8;     // Farben wie beim Roulette
constexpr uint8_t  FEEL_MIN_PLAYERS     = 2;     // Hellseher + mindestens einer, der schiebt
constexpr uint8_t  FEEL_SCALE_LEDS      = 21;    // Skala: 21 LEDs, unten 3 LEDs Lücke (zeigen den Hellseher)
constexpr uint8_t  FEEL_SCALE_FIRST     = 14;    // linkes Ende (LED 0 = oben, Mitte der Skala)
constexpr uint8_t  FEEL_POS_MAX         = 100;   // Zeiger und Ziel 0 … 100 (links … rechts)
constexpr uint8_t  FEEL_TARGET_MIN      = 4;     // Ziel nie ganz am Rand, damit alle Zonen auf die Skala passen
constexpr uint8_t  FEEL_TARGET_MAX      = 96;
constexpr uint8_t  FEEL_ZONE4           = 3;     // Abstand Zeiger–Ziel bis 3 → 4 Punkte (Volltreffer)
constexpr uint8_t  FEEL_ZONE3           = 8;     // bis 8 → 3
constexpr uint8_t  FEEL_ZONE2           = 13;    // bis 13 → 2, darüber 0
constexpr uint32_t FEEL_AUTO_MS         = 6000;  // eingeloggt: so lange Trommelwirbel, dann Auflösung
constexpr uint32_t FEEL_LEAD_MS         = 900;   // Auflösung: Skala erlischt, nur der Zeiger bleibt
constexpr uint32_t FEEL_ZONE_STEP_MS    = 650;   // … dann erscheinen die Zonen 2, 3, 4 nacheinander
constexpr uint32_t FEEL_FINALE_MS       = 1800;  // … Jubel oder Daneben, danach Ergebnis
constexpr uint32_t FEEL_SLEEP_MS        = 15UL * 60UL * 1000UL;
constexpr uint8_t  FEEL_MIN_ROUNDS      = 3;
constexpr uint8_t  FEEL_MAX_ROUNDS      = 15;
constexpr uint8_t  FEEL_DEFAULT_ROUNDS  = 7;
constexpr uint16_t FEEL_OWN_BASE        = 1000;  // Kartennummer: < 1000 Katalog der Web-App, ab 1000 eigene
constexpr uint16_t FEEL_Q_MAX           = 1999;
constexpr uint16_t FEEL_DEFAULT_CATS    = 0x007F;  // Kartenarten (Bits, Bedeutung in der Web-App): alle 7
constexpr uint8_t  FEEL_MAX_CARDS       = 15;    // eigene Karten
constexpr uint8_t  FEEL_SIDE_MAX_CODEPOINTS = 30;  // je Seite einer eigenen Karte
constexpr size_t   FEEL_CARD_BUF        = (FEEL_SIDE_MAX_CODEPOINTS * 2 + 1) * 4 + 1;  // "links|rechts"
constexpr uint8_t  FEEL_CLUE_MAX_CODEPOINTS = 40;  // Hinweis des Hellsehers (optional getippt)
constexpr size_t   FEEL_CLUE_BUF        = FEEL_CLUE_MAX_CODEPOINTS * 4 + 1;

// Konfiguration: Standardwerte und Bereiche (01 §9, D-09)
constexpr uint16_t DEFAULT_YELLOW_MS  = 3000;
constexpr uint16_t DEFAULT_RED_MS     = 6000;
constexpr uint16_t DEFAULT_TAIL_MS    = 1000;
constexpr uint8_t  DEFAULT_BRIGHTNESS = 64;
constexpr uint8_t  DEFAULT_STEADY_R   = 255;     // Warmweiß (D-07)
constexpr uint8_t  DEFAULT_STEADY_G   = 160;
constexpr uint8_t  DEFAULT_STEADY_B   = 60;
constexpr uint8_t  DEFAULT_EFFECT_SPEED = 50;   // Tempo der Effekte 1 … 100, 50 = normal
constexpr bool     DEFAULT_IDLE_GLOW  = true;    // D-30
constexpr uint16_t DEFAULT_THRESHOLD_PCT = 400;  // Schwelle = 4,0 × Ruhepegel (Feldtest 2026-12-12: normaler Zug 9–12 ×, starker 18–25 ×)
constexpr bool     DEFAULT_ALL_AXES      = false; // nur senkrecht (Blasen drücken senkrecht)

constexpr int32_t YELLOW_MIN = 500,  YELLOW_MAX = 30000, YELLOW_STEP = 100;
constexpr int32_t RED_MIN    = 600,  RED_MAX    = 60000, RED_STEP    = 100;
constexpr int32_t RED_GAP    = 100;              // redMs >= yellowMs + RED_GAP
constexpr int32_t TAIL_MIN   = 200,  TAIL_MAX   = 5000,  TAIL_STEP   = 50;
constexpr int32_t EFFECT_SPEED_MIN = 1, EFFECT_SPEED_MAX = 100;
constexpr int32_t THRESHOLD_MIN = 150, THRESHOLD_MAX = 4000, THRESHOLD_STEP = 10;  // Prozent des Ruhepegels

}  // namespace app

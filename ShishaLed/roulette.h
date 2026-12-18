// Shisha-Roulette (FW 0.7.0): Spieler, faires Glücksrad auf dem LED-Ring, Runden und eigene
// Aufgaben-Karten. Ohne Hardwarezugriff (host-testbar); web_api.cpp und der Sketch rufen es auf.
//
// Ablauf: Jedes Handy tritt mit einer eigenen Spieler-ID bei und bekommt eine Farbe. Die Spieler
// teilen sich den Ring in gleich große Segmente (Beitrittsreihenfolge, im Uhrzeigersinn ab LED 0).
// Ein Zug an der Shisha oder „Drehen“ am Handy startet das Rad: Ein Lichtpunkt läuft 3–4 Runden
// und bleibt im Segment des Gewinners stehen. Der Gewinner steht schon beim Start fest (gewichteter
// Zufall), damit Ring und Handys dasselbe zeigen. Die Aufgaben-Karte wählt die Web-App aus
// Kartennummer und Mischwert, so sehen alle Handys dieselbe Karte.
//
// Zustände: Off (kein Spiel) → Ready (wartet auf Drehen) → Spinning → Result (Aufgabe) → Ready …
// Nach ROU_SLEEP_MS ohne Aktion schläft das Spiel: Der Ring zeigt wieder das normale Licht,
// Züge drehen nicht mehr. Jede Aktion am Handy weckt es wieder.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "app_config.h"
#include "color_math.h"

enum class RouState : uint8_t { Off, Ready, Spinning, Result };
enum class RouBy : uint8_t { Button, Pull };

enum class RouErr : uint8_t {
  None,
  InvalidId,    // Spieler-ID nicht 8 Zeichen 0-9 a-z
  InvalidName,  // leer, zu lang, Steuerzeichen, ungültiges UTF-8
  NameTaken,    // Name schon in der Runde (Groß/klein egal)
  Full,         // schon ROU_MAX_PLAYERS Spieler
  ColorTaken,
  OutOfRange,
  Busy,         // Rad dreht gerade (Spieler beitreten/entfernen geht dann nicht)
  TooFew,       // weniger als 2 Spieler
  RoundOpen,    // Aufgabe der letzten Runde noch offen
  Stale,        // Runde schon weiter (z. B. zwei Handys drücken „Erledigt“)
  NoJokers,
  InvalidCard,
  CardsFull,
  EmptyPatch,
};

struct RouPlayer {
  char     id[app::ROU_ID_LEN + 1] = {};
  char     name[app::NAME_BUF] = {};
  uint8_t  color = 0;        // Index in die Palette (rouColor)
  bool     guest = false;    // ohne eigenes Handy, von jemand anderem hinzugefügt
  uint16_t picks = 0;        // so oft dran gewesen
  uint16_t done = 0;         // Aufgaben erledigt
  uint8_t  jokersUsed = 0;
  uint8_t  wait = 1;         // Runden seit dem letzten Mal dran (Fairness)
};

struct RouSpin {
  uint32_t seq = 0;          // laufende Nummer seit dem Einschalten, auch über Spiele hinweg
  uint32_t startMs = 0;
  uint32_t durationMs = 0;
  uint8_t  fromLed = 0;
  uint8_t  toLed = 0;
  uint8_t  turns = 0;
  RouBy    by = RouBy::Button;
  char     winner[app::ROU_ID_LEN + 1] = {};
};

struct RouSettings {
  bool     pullSpin = true;   // ein Zug an der Shisha dreht das Rad
  bool     fair = true;       // wer lange nicht dran war, kommt eher dran
  uint8_t  jokers = app::ROU_DEFAULT_JOKERS;
  uint16_t cats = app::ROU_DEFAULT_CATS;
};

// Teil-Update wie ConfigPatch: Zahlen ungeprüft, Prüfung in applySettings()
struct RouSettingsPatch {
  bool hasPullSpin = false; bool    pullSpin = false;
  bool hasFair = false;     bool    fair = false;
  bool hasJokers = false;   int32_t jokers = 0;
  bool hasCats = false;     int32_t cats = 0;
};

struct RouCard {
  uint16_t id = 0;
  char     text[app::ROU_CARD_BUF] = {};
};

// Farbe eines Spielers für Ring und Web-App (gleiche Reihenfolge in web/index.html)
Rgb rouColor(uint8_t idx);
const char* rouStateName(RouState s);

class Roulette {
 public:
  // Absichtlich nicht im Header definiert: Mit den Startwerten der Felder wäre das Objekt sonst
  // eine Konstante, die der Compiler komplett (≈ 9 KB) als Abbild in den Flash legt (.data).
  // So landet es in .bss und wird beim Start in wenigen Befehlen gefüllt.
  Roulette();

  void seed(uint32_t s);

  // ---- Spieler ----
  // Neuer Spieler oder Änderung (gleiche ID: Name/Farbe ändern). color −1 = automatisch.
  RouErr join(uint32_t now, const char* id, size_t idLen, const char* name, size_t nameLen, bool guest,
              int32_t color = -1);
  // Unbekannte ID: nichts zu tun, kein Fehler.
  RouErr leave(uint32_t now, const char* id, size_t idLen);
  // Spiel beenden: alle Spieler raus. Eigene Karten und Einstellungen bleiben.
  void end();

  // ---- Runde ----
  RouErr spin(uint32_t now, RouBy by);
  // Zugbeginn vom Sensor: dreht, wenn das Spiel bereit ist und Ziehen dreht. true = gedreht.
  bool onPullStarted(uint32_t now);
  RouErr done(uint32_t now, uint32_t seq);
  RouErr joker(uint32_t now, uint32_t seq);
  void wake(uint32_t now);

  RouErr applySettings(uint32_t now, const RouSettingsPatch& p);
  RouErr addCard(uint32_t now, const char* text, size_t len, uint16_t* newId = nullptr);
  void removeCard(uint32_t now, uint16_t id);

  // Drehende → Ergebnis, Schlafen nach ROU_SLEEP_MS. Mindestens alle 20 ms aufrufen.
  void tick(uint32_t now);

  // Füllt px[0 … LED_COUNT−1]. false = Spiel zeigt nichts, normale Anzeige.
  // pullShown: Die LED-Logik zeigt gerade einen Zug oder Fade-out; im Zustand Ready hat der Vorrang
  // (Ziehen dreht nicht, z. B. ausgeschaltet oder nur ein Spieler).
  bool render(uint32_t now, uint8_t brightness, bool pullShown, Rgb* px) const;
  // Das Spiel belegt den Ring (Rekord-Regenbogen dann unterdrücken)
  bool ownsRing() const { return state_ != RouState::Off && !asleep_; }

  // ---- Lesen ----
  RouState state() const { return state_; }
  bool asleep() const { return asleep_; }
  uint32_t version() const { return version_; }
  uint8_t playerCount() const { return count_; }
  const RouPlayer& player(uint8_t i) const { return players_[i]; }
  int findPlayer(const char* id) const;  // −1, wenn unbekannt
  int winnerIndex() const;               // nur in Spinning/Result, sonst −1
  // Segment des Spielers i: erste LED und Anzahl
  void segment(uint8_t i, uint8_t* first, uint8_t* count) const;
  const RouSpin& lastSpin() const { return spin_; }
  uint32_t spinElapsed(uint32_t now) const;
  uint32_t resultElapsed(uint32_t now) const;
  uint32_t sleepInMs(uint32_t now) const;
  uint8_t ballLed() const { return ballLed_; }
  uint32_t cardNo() const { return cardNo_; }
  uint32_t deckSeed() const { return deckSeed_; }
  const RouSettings& settings() const { return settings_; }
  uint8_t cardCount() const { return cardCount_; }
  const RouCard& card(uint8_t i) const { return cards_[i]; }
  uint32_t cardsVersion() const { return cardsVersion_; }

 private:
  uint32_t next();
  void mix(uint32_t v);
  void touch(uint32_t now);
  void startGame();
  uint8_t freeColor() const;
  uint8_t ownerOf(uint8_t led) const;

  RouPlayer   players_[app::ROU_MAX_PLAYERS];
  uint8_t     count_ = 0;
  RouState    state_ = RouState::Off;
  bool        asleep_ = false;
  RouSpin     spin_;
  uint32_t    resultMs_ = 0;
  uint32_t    lastAction_ = 0;
  uint8_t     ballLed_ = 0;
  uint32_t    cardNo_ = 0;
  uint32_t    deckSeed_ = 0;
  uint32_t    version_ = 0;
  uint32_t    rng_ = 0x9E3779B9u;
  char        flashId_[app::ROU_ID_LEN + 1] = {};
  uint32_t    flashMs_ = 0;
  RouSettings settings_;
  RouCard     cards_[app::ROU_MAX_CARDS];
  uint8_t     cardCount_ = 0;
  uint16_t    nextCardId_ = 0;
  uint32_t    cardsVersion_ = 0;
};

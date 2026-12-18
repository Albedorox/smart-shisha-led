// Wolken-Duell (FW 0.8.0): zwei Spieler, abwechselnd, Zeitgefühl statt Kraft. Ohne Hardwarezugriff
// (host-testbar); web_api.cpp und der Sketch rufen es auf.
//
// Der Sensor hört nur, dass gezogen wird, nicht aus welchem Schlauch. Darum ziehen die beiden
// abwechselnd; Ring und Handys zeigen in der Spielerfarbe, wer dran ist. Jede Runde gibt eine
// Zielzeit vor (1,5 … 3 s, für beide gleich). Wer dran ist, zieht möglichst genau so lange.
// Die erste Sekunde zählt der Ring mit, danach ist Blindflug. Je genauer, desto weiter schiebt
// der Zug die Wolke (weißes Licht oben auf dem Ring) zur eigenen Seite. Zu lang bringt nichts,
// genauso wenig wie zu kurz: Belohnt wird nur Genauigkeit, nie Dauer, Stärke oder Anzahl.
//
// Ringaufteilung: LED 0 = Mitte oben, Heimat Spieler A = LED 18 (links), Spieler B = LED 6 (rechts).
// Oberer Bogen: Wolke und Gebiet beider Farben. Unterer Bogen (LED 7 … 17): Zielzeit, eine LED je
// 0,5 s, wächst von der Seite des Spielers aus, der dran ist.
//
// Ablauf: Off → Ready (wartet auf Zug) → Pulling → Scored (Ergebnis) → Ready … → Over.
// Eine Runde = je ein Zug von A und B; wer anfängt, wechselt jede Runde. Erreicht die Wolke am Ende
// einer Runde eine Heimat, ist das Duell vorbei, sonst nach der letzten Runde. Steht es dann
// unentschieden, folgen bis zu DUEL_EXTRA_ROUNDS Entscheidungsrunden.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "app_config.h"
#include "color_math.h"

enum class DuelState : uint8_t { Off, Ready, Pulling, Scored, Over };

enum class DuelErr : uint8_t {
  None,
  InvalidName,  // leer, zu lang, Steuerzeichen, ungültiges UTF-8
  NameTaken,    // beide gleich (Groß/klein egal)
  ColorTaken,   // beide dieselbe Farbe
  OutOfRange,
  NotOver,      // „Revanche“ geht erst nach dem Ende
  NotOff,       // kein Duell (z. B. „Revanche“ ohne Spiel)
  Stale,        // Zug schon weiter (z. B. zwei Handys drücken „Zählt nicht“)
};

struct DuelPlayer {
  char    name[app::NAME_BUF] = {};
  uint8_t color = 0;   // Index in die Palette von roulette.cpp (rouColor)
  int16_t points = 0;  // Summe aller Punkte
  uint8_t hits = 0;    // Züge mit 3 Punkten
};

struct DuelTurn {
  uint8_t  side = 0;      // 0 = A, 1 = B
  uint8_t  round = 0;     // ab 1
  uint16_t targetMs = 0;
  uint16_t ms = 0;        // gemessene Zugdauer (gekappt auf 65 s)
  uint8_t  points = 0;    // 0 … 3
};

class Duel {
 public:
  Duel();

  void seed(uint32_t s);

  // Neues Duell (auch über ein laufendes oder beendetes hinweg). color −1 = Standard (Rot / Blau).
  DuelErr start(uint32_t now, const char* a, size_t aLen, const char* b, size_t bLen, int32_t colorA,
                int32_t colorB, int32_t rounds);
  // Revanche mit denselben Spielern; der andere fängt an.
  DuelErr rematch(uint32_t now);
  // Letzten Zug nicht werten (falscher Schlauch, Fehlstart): derselbe Spieler ist noch mal dran.
  // turn = Nummer des Zuges (turnCount()), damit zwei Handys ihn nicht doppelt streichen.
  DuelErr redo(uint32_t now, uint32_t turn);
  void end();
  void wake(uint32_t now);

  // Zugbeginn vom Sensor. startMs = millis() des (zurückdatierten) Beginns. true = gehört zum Duell.
  bool onPullStarted(uint32_t now, uint32_t seq, uint32_t startMs);
  // Zugende: ms = gemessene Dauer ohne Nachlaufzeit. true = gewertet.
  bool onPullCompleted(uint32_t now, uint32_t seq, uint32_t ms);

  // Ergebnis → nächster Zug, Schlafen nach DUEL_SLEEP_MS. Mindestens alle 20 ms aufrufen.
  void tick(uint32_t now);

  // Füllt px[0 … LED_COUNT−1]. false = Spiel zeigt nichts, normale Anzeige.
  bool render(uint32_t now, uint8_t brightness, Rgb* px) const;
  bool ownsRing() const { return state_ != DuelState::Off && !asleep_; }

  // ---- Lesen ----
  DuelState state() const { return state_; }
  bool asleep() const { return asleep_; }
  uint32_t version() const { return version_; }
  const DuelPlayer& player(uint8_t side) const { return players_[side & 1]; }
  uint8_t rounds() const { return rounds_; }
  uint8_t round() const { return round_; }
  uint8_t side() const { return side_; }          // wer dran ist bzw. zuletzt dran war
  uint16_t targetMs() const { return targetMs_; }
  int8_t pos() const { return pos_; }             // > 0: Wolke Richtung A, < 0: Richtung B
  int8_t winner() const;                          // 0 = A, 1 = B, −1 = unentschieden/offen
  uint8_t turnCount() const { return turnCount_; }
  const DuelTurn& turn(uint8_t i) const { return turns_[i]; }
  uint32_t stateElapsed(uint32_t now) const;
  uint32_t pullElapsed(uint32_t now) const;       // nur in Pulling, sonst 0
  uint32_t sleepInMs(uint32_t now) const;

  // Punkte für eine Abweichung in ms (öffentlich für Tests und Web-App-Doku)
  static uint8_t pointsFor(uint32_t errMs);

 private:
  uint32_t next();
  void touch(uint32_t now);
  void setState(uint32_t now, DuelState s);
  void newRound();
  void advance(uint32_t now);
  void begin(uint32_t now, uint8_t starter);

  DuelPlayer players_[2];
  DuelState  state_ = DuelState::Off;
  bool       asleep_ = false;
  uint8_t    rounds_ = app::DUEL_DEFAULT_ROUNDS;
  uint8_t    round_ = 0;
  uint8_t    firstStarter_ = 0;  // wer in Runde 1 anfängt
  uint8_t    turnInRound_ = 0;   // 0 oder 1
  uint8_t    side_ = 0;
  uint16_t   targetMs_ = 0;
  int8_t     pos_ = 0;
  int8_t     prevPos_ = 0;       // vor dem letzten Zug (Animation)
  uint32_t   stateMs_ = 0;
  uint32_t   pullSeq_ = 0;
  uint32_t   pullStartMs_ = 0;
  uint32_t   lastAction_ = 0;
  uint32_t   version_ = 0;
  uint32_t   rng_ = 0x2545F491u;
  DuelTurn   turns_[app::DUEL_MAX_TURNS];
  uint8_t    turnCount_ = 0;
};

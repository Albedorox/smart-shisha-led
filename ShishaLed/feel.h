// Bauchgefühl (FW 0.10.0): kooperatives Schätzspiel. Der Ring ist die Skala.
// Ohne Hardwarezugriff (host-testbar); web_api.cpp und der Sketch rufen es auf.
//
// Ablauf: Alle treten am eigenen Handy bei. Je Runde ist reihum eine Person Hellseher. Eine Karte
// mit zwei Gegensätzen („kalt ↔ heiß“) spannt sich über den Ring: 21 LEDs von unten links über oben
// nach unten rechts, als Farbverlauf. Irgendwo darauf liegt ein Ziel (0 … 100), das nur das Handy des
// Hellsehers zeigt. Er nennt einen Begriff („Kaffee“), die anderen besprechen sich und schieben
// gemeinsam einen weißen Zeiger über den Ring. Mit „Einloggen“ beginnt ein Trommelwirbel; ein Zug an
// der Shisha oder „Auflösen“ deckt sofort auf, sonst nach FEEL_AUTO_MS von selbst. Bei der Auflösung
// erscheinen die Zonen (2, 3, 4 Punkte) um das Ziel, dann Jubel oder Daneben.
//
// Kooperativ (Standard): Alle sammeln zusammen Punkte über eine Partie von 7 Runden; der Untersetzer
// merkt sich den besten Gruppenwert. Team-Modus: zwei Teams wechseln sich ab; nach dem Einloggen tippt
// das andere Team, ob das Ziel links oder rechts vom Zeiger liegt (1 Punkt, außer beim Volltreffer).
//
// Gezogen wird nie für Punkte: Ein Zug ist höchstens der Auflöse-Knopf.
//
// Zustände: Off → Lobby → Guess → Locked → Reveal → Result → Guess … → Over (Partie vorbei) → Guess …
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "app_config.h"
#include "color_math.h"

enum class FeelState : uint8_t { Off, Lobby, Guess, Locked, Reveal, Result, Over };
enum class FeelBy : uint8_t { Button, Pull, Auto };

enum class FeelErr : uint8_t {
  None,
  InvalidId,     // Spieler-ID nicht 8 Zeichen 0-9 a-z
  InvalidName,
  NameTaken,
  Full,
  ColorTaken,
  OutOfRange,
  Busy,          // Auflösung läuft gerade bzw. Teams nur zwischen den Partien umstellen
  TooFew,        // zu wenige Spieler (Team-Modus: je Team mindestens 2)
  NotPlayer,     // ID gehört zu niemandem in der Runde
  Psychic,       // der Hellseher darf nicht schieben
  NotPsychic,    // nur der Hellseher darf Karte oder Hinweis ändern
  WrongTeam,     // falsches Team für diese Aktion
  WrongState,    // gerade nicht möglich (z. B. Schieben nach dem Einloggen)
  NoSide,        // Team-Modus: das andere Team hat noch nicht links/rechts getippt
  Stale,         // Runde schon weiter
  InvalidCard,
  CardsFull,
  InvalidClue,
  EmptyPatch,
};

struct FeelPlayer {
  char     id[app::ROU_ID_LEN + 1] = {};  // geheim: nur das eigene Handy kennt sie
  uint8_t  uid = 0;                         // öffentlich, eindeutig im Spiel (1 … 255)
  char     name[app::NAME_BUF] = {};
  uint8_t  color = 0;                       // Palette von roulette.cpp (rouColor)
  uint8_t  team = 0;                        // 0 = A, 1 = B (nur im Team-Modus von Bedeutung)
  uint16_t seer = 0;                        // Punkte als Hellseher (alle Partien)
  uint8_t  bulls = 0;                       // Volltreffer als Hellseher
  uint8_t  turns = 0;                       // so oft Hellseher gewesen
};

struct FeelTurn {
  uint16_t q = 0;          // Kartennummer
  uint8_t  target = 0;
  uint8_t  pos = 0;
  uint8_t  points = 0;     // 0, 2, 3, 4 für das Team des Hellsehers
  uint8_t  seer = 0;       // uid des Hellsehers
  uint8_t  team = 0;       // Team des Hellsehers
  int8_t   side = -1;      // Team-Modus: Tipp des anderen Teams (0 = links, 1 = rechts), −1 = keiner
  uint8_t  sidePts = 0;    // 1, wenn der Tipp stimmte (und kein Volltreffer)
  char     clue[app::FEEL_CLUE_BUF] = {};
};

struct FeelSettings {
  bool     pullReveal = true;  // ein Zug an der Shisha löst nach dem Einloggen auf
  bool     mirror = false;     // Skala andersherum (falls der Ring gespiegelt eingebaut ist)
  bool     teams = false;
  uint8_t  rounds = app::FEEL_DEFAULT_ROUNDS;
  uint16_t cats = app::FEEL_DEFAULT_CATS;
};

struct FeelSettingsPatch {
  bool hasPullReveal = false; bool    pullReveal = false;
  bool hasMirror = false;     bool    mirror = false;
  bool hasTeams = false;      bool    teams = false;
  bool hasRounds = false;     int32_t rounds = 0;
  bool hasCats = false;       int32_t cats = 0;
};

struct FeelCard {
  uint16_t id = 0;  // 1 … 999, Kartennummer = FEEL_OWN_BASE + id
  char     text[app::FEEL_CARD_BUF] = {};  // "links|rechts"
};

class Feel {
 public:
  Feel();  // nicht im Header definiert: Objekt landet in .bss (siehe Roulette)

  void seed(uint32_t s);

  // ---- Spieler ----
  // team: −1 = automatisch (kleineres Team), 0/1 = festlegen. Gleiche ID = Name/Farbe/Team ändern.
  FeelErr join(uint32_t now, const char* id, size_t idLen, const char* name, size_t nameLen, int32_t color = -1,
               int32_t team = -1);
  FeelErr remove(uint32_t now, uint8_t uid);
  void end();

  // ---- Runde ----
  // Neue Runde mit Karte q (aus Lobby, Result oder Over). round = aktuelle Rundennummer (gegen Doppeldruck).
  FeelErr next(uint32_t now, uint32_t round, uint16_t q);
  // Nur der Hellseher, solange noch nicht eingeloggt: andere Karte (Ziel bleibt) bzw. Hinweis tippen.
  FeelErr card(uint32_t now, const char* id, size_t idLen, uint32_t round, uint16_t q);
  FeelErr clue(uint32_t now, const char* id, size_t idLen, uint32_t round, const char* text, size_t len);
  // Zeiger schieben (0 … 100): alle außer dem Hellseher, im Team-Modus nur sein Team.
  FeelErr move(uint32_t now, const char* id, size_t idLen, uint32_t round, int32_t pos);
  FeelErr lock(uint32_t now, const char* id, size_t idLen, uint32_t round);
  FeelErr unlock(uint32_t now, const char* id, size_t idLen, uint32_t round);
  // Team-Modus: das andere Team tippt, ob das Ziel links (0) oder rechts (1) vom Zeiger liegt.
  FeelErr side(uint32_t now, const char* id, size_t idLen, uint32_t round, int32_t s);
  FeelErr reveal(uint32_t now, uint32_t round, FeelBy by);
  bool onPullStarted(uint32_t now);  // true = aufgelöst
  void wake(uint32_t now);

  FeelErr applySettings(uint32_t now, const FeelSettingsPatch& p);
  FeelErr addCard(uint32_t now, const char* text, size_t len, uint16_t* newId = nullptr);
  void removeCard(uint32_t now, uint16_t id);

  void tick(uint32_t now);  // mindestens alle 20 ms

  // px[0 … LED_COUNT−1]. false = Spiel zeigt nichts. pullShown: ein Zug läuft; in Lobby und beim
  // Schieben hat sein normales Licht Vorrang.
  bool render(uint32_t now, uint8_t brightness, bool pullShown, Rgb* px) const;
  bool ownsRing() const { return state_ != FeelState::Off && !asleep_; }

  // ---- Lesen ----
  FeelState state() const { return state_; }
  bool asleep() const { return asleep_; }
  uint32_t version() const { return version_; }
  uint32_t round() const { return round_; }
  uint8_t turn() const { return turn_; }        // Runde in der Partie (1 … rounds)
  uint16_t partie() const { return partie_; }   // laufende Partie (1 …)
  uint16_t question() const { return q_; }
  uint8_t target() const { return target_; }
  uint8_t pos() const { return pos_; }
  uint8_t mover() const { return mover_; }      // uid, wer zuletzt geschoben hat (0 = niemand)
  int8_t sideTip() const { return side_; }
  uint8_t sideBy() const { return sideBy_; }
  const char* clueText() const { return clue_; }
  int seerIndex() const { return seer_; }       // −1 = keiner
  uint8_t seerTeam() const { return seer_ >= 0 ? players_[seer_].team : 0; }
  bool ready() const;                           // eingeloggt und (Team-Modus) Seite getippt
  uint32_t autoInMs(uint32_t now) const;
  uint8_t points() const { return points_; }    // Punkte der letzten Auflösung
  uint8_t sidePoints() const { return sidePts_; }
  uint16_t score(uint8_t team) const { return team < 2 ? score_[team] : 0; }  // Koop: score(0)
  uint16_t best() const { return best_; }       // bester Gruppenwert (Koop, aktuelle Rundenzahl)
  bool newBest() const { return newBest_; }
  uint8_t maxScore() const { return (uint8_t)(settings_.rounds * 4); }
  FeelBy revealBy() const { return by_; }
  uint32_t revealMs() const { return app::FEEL_LEAD_MS + 3 * app::FEEL_ZONE_STEP_MS + app::FEEL_FINALE_MS; }
  uint32_t stateElapsed(uint32_t now) const;
  uint32_t sleepInMs(uint32_t now) const;
  uint8_t playerCount() const { return count_; }
  const FeelPlayer& player(uint8_t i) const { return players_[i]; }
  int findById(const char* id) const;
  int findByUid(uint8_t uid) const;
  uint8_t teamSize(uint8_t t) const;
  bool enough() const;
  void segment(uint8_t i, uint8_t* first, uint8_t* count) const;
  const FeelSettings& settings() const { return settings_; }
  uint8_t turnCount() const { return turnCount_; }
  const FeelTurn& turnAt(uint8_t i) const { return turns_[i]; }
  uint8_t cardCount() const { return cardCount_; }
  const FeelCard& ownCard(uint8_t i) const { return cards_[i]; }
  uint32_t cardsVersion() const { return cVersion_; }

  // Punkte für einen Abstand (öffentlich für Tests und die Web-App-Formel)
  static uint8_t pointsFor(uint8_t target, uint8_t pos);
  // Skalenposition (0 … 100) → LED-Index, mit Spiegelung
  uint8_t scaleLed(uint8_t k) const;

 private:
  uint32_t next32();
  void touch(uint32_t now);
  void setState(uint32_t now, FeelState s);
  uint8_t freeColor() const;
  uint8_t ownerOf(uint8_t led) const;
  int idx(const char* id, size_t len) const;  // Spielerindex aus geheimer ID, −1 sonst
  bool canGuess(int i) const;                 // darf schieben/einloggen
  int nextSeer() const;                       // nächster Hellseher reihum
  void deal(uint32_t now);                    // neuer Hellseher und neues Ziel
  void scoreRound();
  void resetPartie();

  FeelPlayer   players_[app::FEEL_MAX_PLAYERS];
  uint8_t      count_ = 0;
  uint8_t      nextUid_ = 0;
  FeelState    state_ = FeelState::Off;
  bool         asleep_ = false;
  uint32_t     round_ = 0;
  uint8_t      turn_ = 0;
  uint16_t     partie_ = 0;
  uint16_t     q_ = 0;
  uint8_t      target_ = 50;
  uint8_t      pos_ = 50;
  uint8_t      mover_ = 0;
  int8_t       side_ = -1;
  uint8_t      sideBy_ = 0;
  char         clue_[app::FEEL_CLUE_BUF] = {};
  int          seer_ = -1;
  uint8_t      lastSeerUid_[2] = {};          // zuletzt Hellseher je Team (Koop: [0])
  uint8_t      points_ = 0;
  uint8_t      sidePts_ = 0;
  uint16_t     score_[2] = {};
  uint16_t     best_ = 0;
  bool         newBest_ = false;
  uint32_t     stateMs_ = 0;
  uint32_t     readyMs_ = 0;
  bool         readySeen_ = false;
  uint32_t     lastAction_ = 0;
  uint32_t     version_ = 0;
  uint32_t     rng_ = 0x2545F491u;
  FeelBy       by_ = FeelBy::Button;
  char         flashId_[app::ROU_ID_LEN + 1] = {};
  uint32_t     flashMs_ = 0;
  FeelTurn     turns_[app::FEEL_MAX_ROUNDS];
  uint8_t      turnCount_ = 0;
  FeelSettings settings_;
  FeelCard     cards_[app::FEEL_MAX_CARDS];
  uint8_t      cardCount_ = 0;
  uint16_t     nextCardId_ = 0;
  uint32_t     cVersion_ = 0;
};

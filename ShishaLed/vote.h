// Wer würde eher? (FW 0.9.0): Gruppen-Abstimmung mit geheimer Wahl am Handy und Auflösung am Ring.
// Ohne Hardwarezugriff (host-testbar); web_api.cpp und der Sketch rufen es auf.
//
// Ablauf: Alle treten am eigenen Handy bei und bekommen eine Farbe und ein Segment am Ring (wie beim
// Roulette). Wer kein Handy hat, wird als Gast eingetragen: Gäste stehen zur Wahl, stimmen aber nicht
// ab. Eine Frage („Wer würde eher …“) erscheint auf allen Handys, jeder tippt geheim auf eine Person.
// Der Ring zeigt nur, WER schon abgestimmt hat (Segment leuchtet auf), nie für wen. Haben alle
// abgestimmt, läuft ein Trommelwirbel; ein Zug an der Shisha oder „Auflösen“ startet die Auflösung
// sofort, sonst nach VOTE_AUTO_MS von selbst. Bei der Auflösung wird der Ring dunkel, dann kommen
// die Stimmen einzeln in zufälliger Reihenfolge an: Jede Person hat einen Block, so groß wie ihr
// Stimmenanteil, der sich mit jeder Stimme weiter füllt. Am Ende blinkt der Sieger, und der Ring
// atmet in seiner Farbe.
//
// Punkte, die zum Weiterspielen reizen, ohne ans Ziehen gebunden zu sein:
// - Titel (wins): so oft die meisten Stimmen bekommen.
// - Gespür (sense): mit der Mehrheit gestimmt. Dazu eine Serie (streak) und die beste Serie.
// - Einstimmig: alle Stimmen für dieselbe Person, wird gezählt und am Ring gefeiert.
//
// Die Fragen selbst stehen in der Web-App (Katalog) bzw. hier als eigene Fragen der Runde. Das Handy,
// das „Nächste Frage“ drückt, wählt die Nummer; der Untersetzer merkt sich die letzten für den
// Rückblick und damit die Handys Wiederholungen vermeiden.
//
// Zustände: Off → Lobby (warten auf erste Frage) → Voting → Reveal → Result → Voting …
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "app_config.h"
#include "color_math.h"

enum class VoteState : uint8_t { Off, Lobby, Voting, Reveal, Result };
enum class VoteBy : uint8_t { Button, Pull, Auto };

enum class VoteErr : uint8_t {
  None,
  InvalidId,    // Spieler-ID nicht 8 Zeichen 0-9 a-z
  InvalidName,
  NameTaken,
  Full,
  ColorTaken,
  OutOfRange,
  Busy,         // Auflösung läuft gerade
  TooFew,       // weniger als 3 Spieler oder weniger als 2 mit Handy
  NotPlayer,    // ID gehört zu niemandem in der Runde
  Guest,        // Gäste stimmen nicht ab
  NotVoting,    // keine offene Frage
  FewVotes,     // weniger als 2 Stimmen
  Stale,        // Runde schon weiter (z. B. zwei Handys drücken „Nächste Frage“)
  InvalidQuestion,
  QuestionsFull,
  EmptyPatch,
};

struct VotePlayer {
  char     id[app::ROU_ID_LEN + 1] = {};  // geheim: nur das eigene Handy kennt sie
  uint8_t  uid = 0;                         // öffentlich, eindeutig im Spiel (1 … 255)
  char     name[app::NAME_BUF] = {};
  uint8_t  color = 0;                       // Index in die Palette von roulette.cpp (rouColor)
  bool     guest = false;
  int8_t   vote = -1;                       // Index des Gewählten in dieser Runde, −1 = noch nicht
  uint16_t wins = 0;                        // Titel: meiste Stimmen bekommen
  uint16_t sense = 0;                       // Gespür: mit der Mehrheit gestimmt
  uint8_t  streak = 0;                      // Gespür-Serie
  uint8_t  best = 0;                        // beste Serie
};

struct VoteRound {
  uint16_t q = 0;        // Fragennummer
  uint8_t  votes = 0;    // abgegebene Stimmen
  uint8_t  top = 0;      // Stimmen des/der Sieger
  uint8_t  win[3] = {};  // uid der Sieger (höchstens 3 bei Gleichstand, 0 = leer)
};

struct VoteSettings {
  bool     pullReveal = true;   // ein Zug an der Shisha löst auf, sobald alle abgestimmt haben
  bool     open = false;        // nach der Auflösung zeigen, wer wen gewählt hat
  uint16_t cats = app::VOTE_DEFAULT_CATS;
};

struct VoteSettingsPatch {
  bool hasPullReveal = false; bool    pullReveal = false;
  bool hasOpen = false;       bool    open = false;
  bool hasCats = false;       int32_t cats = 0;
};

struct VoteQuestion {
  uint16_t id = 0;  // 1 … 999, Fragennummer = VOTE_OWN_BASE + id
  char     text[app::VOTE_Q_BUF] = {};
};

class Vote {
 public:
  // Nicht im Header definiert, damit das Objekt in .bss landet (siehe Roulette)
  Vote();

  void seed(uint32_t s);

  // ---- Spieler ----
  VoteErr join(uint32_t now, const char* id, size_t idLen, const char* name, size_t nameLen, bool guest,
               int32_t color = -1);
  // Spieler entfernen (über die öffentliche uid). Unbekannt: nichts zu tun.
  VoteErr remove(uint32_t now, uint8_t uid);
  void end();

  // ---- Runde ----
  // Neue Frage q (Katalog < 1000, eigene ab 1000). round = aktuelle Rundennummer (gegen Doppeldruck);
  // auch zum Überspringen einer offenen Frage.
  VoteErr next(uint32_t now, uint32_t round, uint16_t q);
  // Stimme abgeben oder ändern: Spieler mit geheimer id wählt Person forUid.
  VoteErr vote(uint32_t now, const char* id, size_t idLen, uint8_t forUid, uint32_t round);
  VoteErr reveal(uint32_t now, uint32_t round, VoteBy by);
  // Zugbeginn vom Sensor: löst auf, wenn alle abgestimmt haben und Ziehen auflöst. true = aufgelöst.
  bool onPullStarted(uint32_t now);
  void wake(uint32_t now);

  VoteErr applySettings(uint32_t now, const VoteSettingsPatch& p);
  VoteErr addQuestion(uint32_t now, const char* text, size_t len, uint16_t* newId = nullptr);
  void removeQuestion(uint32_t now, uint16_t id);

  // Auto-Auflösung, Auflösung → Ergebnis, Schlafen. Mindestens alle 20 ms aufrufen.
  void tick(uint32_t now);

  // Füllt px[0 … LED_COUNT−1]. false = Spiel zeigt nichts, normale Anzeige.
  // pullShown: Die LED-Logik zeigt gerade einen Zug; in der Lobby und beim Abstimmen hat er Vorrang.
  bool render(uint32_t now, uint8_t brightness, bool pullShown, Rgb* px) const;
  bool ownsRing() const { return state_ != VoteState::Off && !asleep_; }

  // ---- Lesen ----
  VoteState state() const { return state_; }
  bool asleep() const { return asleep_; }
  uint32_t version() const { return version_; }
  uint32_t round() const { return round_; }
  uint16_t question() const { return q_; }
  uint8_t playerCount() const { return count_; }
  const VotePlayer& player(uint8_t i) const { return players_[i]; }
  int findById(const char* id) const;   // −1, wenn unbekannt
  int findByUid(uint8_t uid) const;     // −1, wenn unbekannt
  uint8_t voters() const;               // Spieler mit Handy
  uint8_t votesCast() const;            // abgegebene Stimmen in dieser Runde
  bool allIn() const;                   // alle mit Handy haben abgestimmt (mindestens 2)
  uint32_t autoInMs(uint32_t now) const;  // Zeit bis zur Auto-Auflösung, 0 = keine
  void segment(uint8_t i, uint8_t* first, uint8_t* count) const;
  // Auflösung: Stimmen je Spieler (Index), Reihenfolge des Eintreffens (Spielerindex je Stimme)
  uint8_t tally(uint8_t i) const { return i < count_ ? tally_[i] : 0; }
  uint8_t orderLen() const { return orderLen_; }
  uint8_t order(uint8_t k) const { return order_[k]; }
  uint8_t top() const { return top_; }
  bool isWinner(uint8_t i) const { return i < count_ && tally_[i] == top_ && top_ > 0; }
  bool unanimous() const { return top_ > 0 && top_ == orderLen_ && orderLen_ >= app::VOTE_MIN_VOTERS; }
  uint16_t unanimousCount() const { return unanimous_; }
  VoteBy revealBy() const { return by_; }
  uint32_t revealMs() const;            // Gesamtdauer der Auflösung
  uint32_t stateElapsed(uint32_t now) const;
  uint32_t sleepInMs(uint32_t now) const;
  const VoteSettings& settings() const { return settings_; }
  uint8_t historyLen() const { return histLen_; }
  // i = 0 älteste behaltene Runde
  const VoteRound& history(uint8_t i) const;
  uint8_t questionCount() const { return qCount_; }
  const VoteQuestion& ownQuestion(uint8_t i) const { return questions_[i]; }
  uint32_t questionsVersion() const { return qVersion_; }

 private:
  uint32_t next32();
  void touch(uint32_t now);
  void setState(uint32_t now, VoteState s);
  void startGame();
  uint8_t freeColor() const;
  uint8_t ownerOf(uint8_t led) const;
  void clearVotes();
  void score();
  // Block der Person i bei der Auflösung: erste LED und Anzahl (nach Stimmenanteil)
  void block(uint8_t i, uint8_t* first, uint8_t* count) const;

  VotePlayer   players_[app::VOTE_MAX_PLAYERS];
  uint8_t      count_ = 0;
  uint8_t      nextUid_ = 0;
  VoteState    state_ = VoteState::Off;
  bool         asleep_ = false;
  uint32_t     round_ = 0;
  uint16_t     q_ = 0;
  uint32_t     stateMs_ = 0;
  uint32_t     allInMs_ = 0;
  bool         allInSeen_ = false;
  uint32_t     lastAction_ = 0;
  uint32_t     version_ = 0;
  uint32_t     rng_ = 0x1B873593u;
  VoteBy       by_ = VoteBy::Button;
  uint8_t      tally_[app::VOTE_MAX_PLAYERS] = {};
  uint8_t      order_[app::VOTE_MAX_PLAYERS] = {};
  uint8_t      orderLen_ = 0;
  uint8_t      top_ = 0;
  uint16_t     unanimous_ = 0;
  char         flashId_[app::ROU_ID_LEN + 1] = {};
  uint32_t     flashMs_ = 0;
  VoteRound    hist_[app::VOTE_HISTORY];
  uint8_t      histStart_ = 0;
  uint8_t      histLen_ = 0;
  VoteSettings settings_;
  VoteQuestion questions_[app::VOTE_MAX_QUESTIONS];
  uint8_t      qCount_ = 0;
  uint16_t     nextQId_ = 0;
  uint32_t     qVersion_ = 0;
};

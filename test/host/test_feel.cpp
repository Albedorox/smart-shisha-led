#include <cstring>

#include "app_config.h"
#include "feel.h"
#include "test.h"

namespace {

const char* IDS[8] = {"bbbbbbb1", "bbbbbbb2", "bbbbbbb3", "bbbbbbb4", "bbbbbbb5", "bbbbbbb6", "bbbbbbb7", "bbbbbbb8"};

FeelErr join(Feel& f, uint32_t now, int i, const char* name, int32_t color = -1, int32_t team = -1) {
  return f.join(now, IDS[i], 8, name, strlen(name), color, team);
}

int seer(const Feel& f) { return f.seerIndex(); }
// irgendein Spieler, der schieben darf
int guesser(const Feel& f) {
  for (uint8_t i = 0; i < f.playerCount(); i++) {
    if ((int)i == f.seerIndex()) continue;
    if (f.settings().teams && f.player(i).team != f.seerTeam()) continue;
    return i;
  }
  return -1;
}
int opponent(const Feel& f) {
  for (uint8_t i = 0; i < f.playerCount(); i++) {
    if (f.player(i).team != f.seerTeam()) return i;
  }
  return -1;
}

FeelErr move(Feel& f, uint32_t now, int i, int32_t pos) { return f.move(now, IDS[i], 8, f.round(), pos); }
FeelErr lock(Feel& f, uint32_t now, int i) { return f.lock(now, IDS[i], 8, f.round()); }

void setup3(Feel& f, uint32_t now = 0) {
  CHECK(join(f, now, 0, "Mia") == FeelErr::None);
  CHECK(join(f, now, 1, "Tom") == FeelErr::None);
  CHECK(join(f, now, 2, "Ali") == FeelErr::None);
}

// Spielt eine Runde: Zeiger auf pos, einloggen, auflösen, Auflösung durchlaufen
void playRound(Feel& f, uint32_t& now, int32_t pos) {
  const int g = guesser(f);
  CHECK(move(f, now, g, pos) == FeelErr::None);
  CHECK(lock(f, now, g) == FeelErr::None);
  CHECK(f.reveal(now, f.round(), FeelBy::Button) == FeelErr::None);
  now += f.revealMs() + 10;
  f.tick(now);
}

uint32_t frameCurrentMa(const Rgb* px) {
  uint32_t s = 0;
  for (uint16_t i = 0; i < app::LED_COUNT; i++) s += (uint32_t)px[i].r + px[i].g + px[i].b;
  return s * app::LED_MA_PER_CHANNEL / 255;
}

}  // namespace

TEST("Bauchgefühl: Punkte nach Abstand") {
  CHECK_EQ(Feel::pointsFor(50, 50), 4);
  CHECK_EQ(Feel::pointsFor(50, 53), 4);
  CHECK_EQ(Feel::pointsFor(50, 46), 3);
  CHECK_EQ(Feel::pointsFor(50, 58), 3);
  CHECK_EQ(Feel::pointsFor(50, 37), 2);
  CHECK_EQ(Feel::pointsFor(50, 63), 2);
  CHECK_EQ(Feel::pointsFor(50, 64), 0);
  CHECK_EQ(Feel::pointsFor(4, 100), 0);
}

TEST("Bauchgefühl: Beitritt, Mindestzahl, Reihum-Hellseher") {
  Feel f;
  CHECK(f.state() == FeelState::Off);
  CHECK(f.join(0, "kurz", 4, "Mia", 3) == FeelErr::InvalidId);
  CHECK(join(f, 0, 0, "Mia") == FeelErr::None);
  CHECK(f.state() == FeelState::Lobby);
  CHECK(join(f, 0, 1, "mia") == FeelErr::NameTaken);
  CHECK(join(f, 0, 1, "Tom", f.player(0).color) == FeelErr::ColorTaken);
  CHECK(join(f, 0, 1, "Tom", -1, 2) == FeelErr::OutOfRange);
  CHECK(f.next(0, 0, 3) == FeelErr::TooFew);
  CHECK(join(f, 0, 1, "Tom") == FeelErr::None);
  CHECK(join(f, 0, 2, "Ali") == FeelErr::None);
  CHECK(f.next(0, 1, 3) == FeelErr::Stale);
  CHECK(f.next(0, 0, 5000) == FeelErr::InvalidCard);
  CHECK(f.next(0, 0, 3) == FeelErr::None);
  CHECK(f.state() == FeelState::Guess);
  CHECK_EQ(f.turn(), 1);
  CHECK_EQ(f.partie(), 1);
  CHECK_EQ(seer(f), 0);
  CHECK(f.target() >= app::FEEL_TARGET_MIN && f.target() <= app::FEEL_TARGET_MAX);
  CHECK_EQ(f.pos(), 50);
  uint32_t now = 0;
  playRound(f, now, 50);
  CHECK(f.state() == FeelState::Result);
  CHECK(f.next(now, f.round(), 4) == FeelErr::None);
  CHECK_EQ(seer(f), 1);
  playRound(f, now, 50);
  CHECK(f.next(now, f.round(), 5) == FeelErr::None);
  CHECK_EQ(seer(f), 2);
  playRound(f, now, 50);
  CHECK(f.next(now, f.round(), 6) == FeelErr::None);
  CHECK_EQ(seer(f), 0);  // wieder von vorn
}

TEST("Bauchgefühl: nur die anderen schieben, Hellseher ändert Karte und Hinweis") {
  Feel f;
  setup3(f);
  CHECK(f.next(0, 0, 3) == FeelErr::None);
  const int s = seer(f), g = guesser(f);
  CHECK(move(f, 10, s, 20) == FeelErr::Psychic);
  CHECK(move(f, 10, g, 101) == FeelErr::OutOfRange);
  CHECK(f.move(10, "zzzzzzzz", 8, f.round(), 20) == FeelErr::NotPlayer);
  CHECK(f.move(10, IDS[g], 8, f.round() + 1, 20) == FeelErr::Stale);
  const uint32_t v = f.version();
  CHECK(move(f, 10, g, 20) == FeelErr::None);
  CHECK_EQ(f.pos(), 20);
  CHECK_EQ(f.mover(), f.player(g).uid);
  CHECK(f.version() != v);
  // Karte tauschen: nur der Hellseher, Ziel bleibt, Zeiger zurück zur Mitte
  const uint8_t tg = f.target();
  CHECK(f.card(20, IDS[g], 8, f.round(), 9) == FeelErr::NotPsychic);
  CHECK(f.card(20, IDS[s], 8, f.round(), 9) == FeelErr::None);
  CHECK_EQ(f.question(), 9);
  CHECK_EQ(f.target(), tg);
  CHECK_EQ(f.pos(), 50);
  // Hinweis
  CHECK(f.clue(30, IDS[g], 8, f.round(), "Kaffee", 6) == FeelErr::NotPsychic);
  CHECK(f.clue(30, IDS[s], 8, f.round(), "  Kaffee ", 9) == FeelErr::None);
  CHECK(!strcmp(f.clueText(), "Kaffee"));
  const char* longClue = "Das ist ein viel zu langer Hinweis mit mehr als vierzig Zeichen";
  CHECK(f.clue(30, IDS[s], 8, f.round(), longClue, strlen(longClue)) == FeelErr::InvalidClue);
  CHECK(f.clue(30, IDS[s], 8, f.round(), "a\nb", 3) == FeelErr::InvalidClue);
  CHECK(f.clue(30, IDS[s], 8, f.round(), "", 0) == FeelErr::None);
  CHECK(!strcmp(f.clueText(), ""));
  // Einloggen: kein Schieben mehr, Entsperren geht
  CHECK(lock(f, 40, s) == FeelErr::Psychic);
  CHECK(lock(f, 40, g) == FeelErr::None);
  CHECK(f.state() == FeelState::Locked);
  CHECK(lock(f, 40, g) == FeelErr::None);  // doppelt: kein Fehler
  CHECK(move(f, 50, g, 30) == FeelErr::WrongState);
  CHECK(f.card(50, IDS[s], 8, f.round(), 2) == FeelErr::WrongState);
  CHECK(f.unlock(60, IDS[g], 8, f.round()) == FeelErr::None);
  CHECK(f.state() == FeelState::Guess);
  CHECK(move(f, 70, g, 30) == FeelErr::None);
  CHECK(f.next(70, f.round(), 1) == FeelErr::WrongState);
}

TEST("Bauchgefühl: Trommelwirbel, Zug und Auto-Auflösung, Wertung") {
  Feel f;
  setup3(f);
  CHECK(f.next(0, 0, 3) == FeelErr::None);
  const int g = guesser(f);
  CHECK(!f.onPullStarted(5));  // noch nicht eingeloggt
  const uint8_t tg = f.target();
  CHECK(move(f, 10, g, tg) == FeelErr::None);
  CHECK(lock(f, 100, g) == FeelErr::None);
  CHECK(f.ready());
  CHECK_EQ(f.autoInMs(100), app::FEEL_AUTO_MS);
  CHECK(f.onPullStarted(200));
  CHECK(f.state() == FeelState::Reveal);
  CHECK(f.revealBy() == FeelBy::Pull);
  CHECK_EQ(f.points(), 4);
  CHECK_EQ(f.score(0), 4);
  CHECK_EQ(f.player(seer(f)).seer, 4);
  CHECK_EQ(f.player(seer(f)).bulls, 1);
  CHECK(f.join(300, "zzzzzzzz", 8, "Neu", 3) == FeelErr::Busy);
  CHECK(f.remove(300, f.player(0).uid) == FeelErr::Busy);
  f.tick(200 + f.revealMs() - 1);
  CHECK(f.state() == FeelState::Reveal);
  f.tick(200 + f.revealMs());
  CHECK(f.state() == FeelState::Result);
  CHECK_EQ(f.turnCount(), 1);
  CHECK_EQ(f.turnAt(0).points, 4);
  CHECK_EQ(f.turnAt(0).target, tg);
  // Auto-Auflösung, ohne Ziehen
  uint32_t now = 10000;
  CHECK(f.next(now, f.round(), 4) == FeelErr::None);
  const int g2 = guesser(f);
  const uint8_t far = f.target() > 50 ? 0 : 100;
  CHECK(move(f, now, g2, far) == FeelErr::None);
  CHECK(lock(f, now, g2) == FeelErr::None);
  f.tick(now + app::FEEL_AUTO_MS - 1);
  CHECK(f.state() == FeelState::Locked);
  f.tick(now + app::FEEL_AUTO_MS);
  CHECK(f.state() == FeelState::Reveal);
  CHECK(f.revealBy() == FeelBy::Auto);
  CHECK_EQ(f.points(), 0);
  CHECK_EQ(f.score(0), 4);
}

TEST("Bauchgefühl: Partie endet, Bestwert, neue Partie") {
  Feel f;
  setup3(f);
  FeelSettingsPatch p;
  p.hasRounds = true;
  p.rounds = 3;
  CHECK(f.applySettings(0, p) == FeelErr::None);
  uint32_t now = 0;
  for (int r = 0; r < 3; r++) {
    CHECK(f.next(now, f.round(), (uint16_t)r) == FeelErr::None);
    playRound(f, now, f.target());
  }
  CHECK(f.state() == FeelState::Over);
  CHECK_EQ(f.score(0), 12);
  CHECK_EQ(f.maxScore(), 12);
  CHECK_EQ(f.best(), 12);
  CHECK(f.newBest());
  CHECK(f.next(now, f.round(), 7) == FeelErr::None);
  CHECK_EQ(f.partie(), 2);
  CHECK_EQ(f.turn(), 1);
  CHECK_EQ(f.score(0), 0);
  CHECK_EQ(f.turnCount(), 0);
  for (int r = 0; r < 3; r++) {
    if (r) CHECK(f.next(now, f.round(), (uint16_t)r) == FeelErr::None);
    playRound(f, now, f.target() > 50 ? 0 : 100);
  }
  CHECK(f.state() == FeelState::Over);
  CHECK_EQ(f.score(0), 0);
  CHECK_EQ(f.best(), 12);
  CHECK(!f.newBest());
  // Rundenzahl ändern setzt den Bestwert zurück
  p.rounds = 5;
  CHECK(f.applySettings(now, p) == FeelErr::None);
  CHECK_EQ(f.best(), 0);
  p.rounds = 2;
  CHECK(f.applySettings(now, p) == FeelErr::OutOfRange);
}

TEST("Bauchgefühl: Spieler verlassen die Runde") {
  Feel f;
  setup3(f);
  CHECK(f.next(0, 0, 3) == FeelErr::None);
  const uint32_t r0 = f.round();
  // Hellseher geht: neuer Hellseher, neue Rundennummer, gleiche Karte
  CHECK(f.remove(10, f.player(seer(f)).uid) == FeelErr::None);
  CHECK(f.state() == FeelState::Guess);
  CHECK(f.round() != r0);
  CHECK(seer(f) >= 0);
  CHECK_EQ(f.question(), 3);
  CHECK_EQ(f.turn(), 1);
  // nur noch einer: Runde abgebrochen, zählt nicht
  CHECK(f.remove(20, f.player(guesser(f)).uid) == FeelErr::None);
  CHECK(f.state() == FeelState::Lobby);
  CHECK_EQ(f.turn(), 0);
  CHECK(join(f, 30, 4, "Lea") == FeelErr::None);
  CHECK(f.next(30, f.round(), 3) == FeelErr::None);
  CHECK_EQ(f.turn(), 1);
  CHECK_EQ(f.partie(), 1);
  CHECK(f.remove(40, 99) == FeelErr::None);  // unbekannt: nichts zu tun
  f.remove(50, f.player(0).uid);
  f.remove(50, f.player(0).uid);
  CHECK(f.state() == FeelState::Off);
}

TEST("Bauchgefühl: Team-Modus mit Links/Rechts-Tipp") {
  Feel f;
  FeelSettingsPatch p;
  p.hasTeams = true;
  p.teams = true;
  setup3(f);
  CHECK(f.applySettings(0, p) == FeelErr::None);
  CHECK(f.settings().teams);
  CHECK(f.next(0, 0, 1) == FeelErr::TooFew);  // je Team mindestens 2
  CHECK(join(f, 0, 3, "Lea") == FeelErr::None);
  CHECK_EQ(f.teamSize(0), 2);
  CHECK_EQ(f.teamSize(1), 2);
  CHECK(f.next(0, 0, 1) == FeelErr::None);
  CHECK_EQ(f.seerTeam(), 0);  // Runde 1: Team A
  const int g = guesser(f), o = opponent(f);
  CHECK(g >= 0 && o >= 0);
  CHECK(move(f, 10, o, 30) == FeelErr::WrongTeam);
  CHECK(join(f, 10, g, f.player(g).name, -1, 1) == FeelErr::Busy);  // kein Teamwechsel mitten in der Runde
  const uint8_t tg = f.target();
  const int32_t pos = tg >= 50 ? tg - 6 : tg + 6;  // 3 Punkte, Ziel liegt auf bekannter Seite
  CHECK(move(f, 10, g, pos) == FeelErr::None);
  CHECK(f.side(15, IDS[o], 8, f.round(), 0) == FeelErr::WrongState);  // erst nach dem Einloggen
  CHECK(lock(f, 20, g) == FeelErr::None);
  CHECK(!f.ready());
  CHECK(f.reveal(25, f.round(), FeelBy::Button) == FeelErr::NoSide);
  CHECK(!f.onPullStarted(25));
  f.tick(20 + app::FEEL_AUTO_MS + 5);
  CHECK(f.state() == FeelState::Locked);  // ohne Tipp keine Auto-Auflösung
  CHECK(f.side(30, IDS[g], 8, f.round(), 0) == FeelErr::WrongTeam);
  CHECK(f.side(30, IDS[o], 8, f.round(), 2) == FeelErr::OutOfRange);
  const int rightSide = tg > pos ? 1 : 0;
  CHECK(f.side(30, IDS[o], 8, f.round(), rightSide) == FeelErr::None);
  CHECK(f.ready());
  CHECK(f.reveal(40, f.round(), FeelBy::Button) == FeelErr::None);
  CHECK_EQ(f.points(), 3);
  CHECK_EQ(f.sidePoints(), 1);
  CHECK_EQ(f.score(0), 3);
  CHECK_EQ(f.score(1), 1);
  uint32_t now = 40 + f.revealMs() + 1;
  f.tick(now);
  CHECK(f.state() == FeelState::Result);
  // Runde 2: Team B ist dran
  CHECK(f.next(now, f.round(), 2) == FeelErr::None);
  CHECK_EQ(f.seerTeam(), 1);
  // Teams nur zwischen den Partien umstellen
  p.teams = false;
  CHECK(f.applySettings(now, p) == FeelErr::Busy);
}

TEST("Bauchgefühl: Volltreffer im Team-Modus gibt dem anderen Team nichts") {
  Feel f;
  for (int i = 0; i < 4; i++) {
    char n[4] = {'P', (char)('0' + i), 0};
    CHECK(join(f, 0, i, n) == FeelErr::None);
  }
  FeelSettingsPatch p;
  p.hasTeams = true;
  p.teams = true;
  CHECK(f.applySettings(0, p) == FeelErr::None);
  CHECK(f.next(0, 0, 1) == FeelErr::None);
  const int g = guesser(f), o = opponent(f);
  const uint8_t tg = f.target();
  CHECK(move(f, 0, g, tg - 1) == FeelErr::None);  // Ziel liegt rechts davon, aber Volltreffer
  CHECK(lock(f, 0, g) == FeelErr::None);
  CHECK(f.side(0, IDS[o], 8, f.round(), 1) == FeelErr::None);
  CHECK(f.reveal(0, f.round(), FeelBy::Button) == FeelErr::None);
  CHECK_EQ(f.points(), 4);
  CHECK_EQ(f.sidePoints(), 0);
}

TEST("Bauchgefühl: eigene Karten") {
  Feel f;
  uint16_t id = 0;
  CHECK(f.addCard(0, "kalt", 4, &id) == FeelErr::InvalidCard);
  CHECK(f.addCard(0, "a|b|c", 5, &id) == FeelErr::InvalidCard);
  CHECK(f.addCard(0, " |heiß", 7, &id) == FeelErr::InvalidCard);
  CHECK(f.addCard(0, " Langweilig | Spannend ", 23, &id) == FeelErr::None);
  CHECK_EQ(f.cardCount(), 1);
  CHECK(!strcmp(f.ownCard(0).text, "Langweilig|Spannend"));
  CHECK(id >= 1 && id <= 999);
  for (int i = 1; i < app::FEEL_MAX_CARDS; i++) CHECK(f.addCard(0, "x|y", 3) == FeelErr::None);
  CHECK(f.addCard(0, "x|y", 3) == FeelErr::CardsFull);
  const uint32_t cv = f.cardsVersion();
  f.removeCard(0, id);
  CHECK_EQ(f.cardCount(), app::FEEL_MAX_CARDS - 1);
  CHECK(f.cardsVersion() != cv);
}

TEST("Bauchgefühl: Ring – Skala, Zeiger, Spiegelung, Stromgrenze") {
  Feel f;
  setup3(f);
  // Skala: links unten (LED 14) über oben (0) nach rechts unten (10)
  CHECK_EQ(f.scaleLed(0), 14);
  CHECK_EQ(f.scaleLed(10), 0);
  CHECK_EQ(f.scaleLed(20), 10);
  CHECK(f.next(0, 0, 3) == FeelErr::None);
  Rgb px[app::LED_COUNT];
  CHECK(!f.render(10, 255, true, px));  // Zug läuft: normales Licht
  CHECK(f.render(10, 255, false, px));
  // Zeiger auf 0: LED 14 hell und weißlich
  CHECK(move(f, 10, guesser(f), 0) == FeelErr::None);
  CHECK(f.render(20, 255, false, px));
  CHECK(px[14].g > 150 && px[14].r > 150);
  CHECK(px[0].r + px[0].g + px[0].b < px[14].r + px[14].g + px[14].b);
  FeelSettingsPatch p;
  p.hasMirror = true;
  p.mirror = true;
  CHECK(f.applySettings(30, p) == FeelErr::None);
  CHECK_EQ(f.scaleLed(0), 10);
  CHECK_EQ(f.scaleLed(20), 14);
  CHECK(f.render(40, 255, false, px));
  CHECK(px[10].g > 150 && px[10].r > 150);
  // Jede Phase hält die Stromgrenze ein
  uint32_t now = 100;
  CHECK(lock(f, now, guesser(f)) == FeelErr::None);
  for (uint32_t t = 0; t < app::FEEL_AUTO_MS; t += 97) {
    CHECK(f.render(now + t, 255, true, px));  // nach dem Einloggen gehört der Ring dem Spiel
    CHECK(frameCurrentMa(px) <= app::LED_CURRENT_LIMIT_MA + 5);
  }
  CHECK(f.reveal(now, f.round(), FeelBy::Button) == FeelErr::None);
  for (uint32_t t = 0; t < f.revealMs() + 3000; t += 53) {
    f.tick(now + t);
    CHECK(f.render(now + t, 255, false, px));
    CHECK(frameCurrentMa(px) <= app::LED_CURRENT_LIMIT_MA + 5);
  }
  CHECK(f.state() == FeelState::Result);
}

TEST("Bauchgefühl: Pause nach 15 Minuten") {
  Feel f;
  setup3(f);
  f.tick(app::FEEL_SLEEP_MS - 1);
  CHECK(!f.asleep());
  f.tick(app::FEEL_SLEEP_MS);
  CHECK(f.asleep());
  CHECK(!f.ownsRing());
  Rgb px[app::LED_COUNT];
  CHECK(!f.render(app::FEEL_SLEEP_MS, 255, false, px));
  f.wake(app::FEEL_SLEEP_MS + 1);
  CHECK(!f.asleep());
  f.end();
  CHECK(f.state() == FeelState::Off);
  CHECK_EQ(f.playerCount(), 0);
}

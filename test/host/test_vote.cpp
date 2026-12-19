#include <cstring>

#include "app_config.h"
#include "test.h"
#include "vote.h"

namespace {

const char* IDS[8] = {"aaaaaaa1", "aaaaaaa2", "aaaaaaa3", "aaaaaaa4", "aaaaaaa5", "aaaaaaa6", "aaaaaaa7", "aaaaaaa8"};

VoteErr join(Vote& v, uint32_t now, int i, const char* name, bool guest = false, int32_t color = -1) {
  return v.join(now, IDS[i], 8, name, strlen(name), guest, color);
}

uint8_t uid(const Vote& v, int i) { return v.player((uint8_t)i).uid; }

VoteErr cast(Vote& v, uint32_t now, int voter, int target) {
  return v.vote(now, IDS[voter], 8, uid(v, target), v.round());
}

// Mia, Tom, Ali mit Handy, Gast Lea
void setup4(Vote& v, uint32_t now = 0) {
  CHECK(join(v, now, 0, "Mia") == VoteErr::None);
  CHECK(join(v, now, 1, "Tom") == VoteErr::None);
  CHECK(join(v, now, 2, "Ali") == VoteErr::None);
  CHECK(join(v, now, 3, "Lea", true) == VoteErr::None);
}

uint32_t frameCurrentMa(const Rgb* px) {
  uint32_t s = 0;
  for (uint16_t i = 0; i < app::LED_COUNT; i++) s += (uint32_t)px[i].r + px[i].g + px[i].b;
  return s * app::LED_MA_PER_CHANNEL / 255;
}

}  // namespace

TEST("Abstimmung: Beitritt, Gäste, uid eindeutig") {
  Vote v;
  CHECK(v.state() == VoteState::Off);
  CHECK(v.join(0, "kurz", 4, "Mia", 3, false) == VoteErr::InvalidId);
  CHECK(join(v, 0, 0, "") == VoteErr::InvalidName);
  CHECK(join(v, 0, 0, "Mia") == VoteErr::None);
  CHECK(v.state() == VoteState::Lobby);
  CHECK(join(v, 0, 1, "mia") == VoteErr::NameTaken);
  CHECK(join(v, 0, 1, "Tom", false, v.player(0).color) == VoteErr::ColorTaken);
  CHECK(join(v, 0, 1, "Tom") == VoteErr::None);
  CHECK(join(v, 0, 2, "Lea", true) == VoteErr::None);
  CHECK(v.player(2).guest);
  CHECK_EQ(v.voters(), 2);
  CHECK(uid(v, 0) != 0 && uid(v, 0) != uid(v, 1) && uid(v, 1) != uid(v, 2));
  CHECK(v.player(0).color != v.player(1).color);
  // gleiche ID: Name ändern, kein neuer Spieler
  CHECK(join(v, 0, 0, "Mira") == VoteErr::None);
  CHECK_EQ(v.playerCount(), 3);
  CHECK(!strcmp(v.player(0).name, "Mira"));
  for (int i = 3; i < 8; i++) {
    char n[8] = {'P', (char)('0' + i), 0};
    CHECK(join(v, 0, i, n) == VoteErr::None);
  }
  CHECK(v.join(0, "zzzzzzzz", 8, "Neu", 3, false) == VoteErr::Full);
}

TEST("Abstimmung: Frage braucht 3 Spieler und 2 mit Handy, Rundennummer gegen Doppeldruck") {
  Vote v;
  CHECK(v.next(0, 0, 5) == VoteErr::TooFew);
  join(v, 0, 0, "Mia");
  join(v, 0, 1, "Lea", true);
  join(v, 0, 2, "Ben", true);
  CHECK(v.next(0, 0, 5) == VoteErr::TooFew);  // nur 1 mit Handy
  join(v, 0, 3, "Tom");
  CHECK(v.next(0, 1, 5) == VoteErr::Stale);
  CHECK(v.next(0, 0, app::VOTE_Q_MAX + 1) == VoteErr::InvalidQuestion);
  CHECK(v.next(0, 0, 5) == VoteErr::None);
  CHECK(v.state() == VoteState::Voting);
  CHECK_EQ(v.round(), 1u);
  CHECK_EQ(v.question(), 5);
  CHECK(v.next(0, 0, 6) == VoteErr::Stale);  // zweites Handy drückt gleichzeitig
  CHECK(v.next(0, 1, 6) == VoteErr::None);   // Überspringen
  CHECK_EQ(v.question(), 6);
}

TEST("Abstimmung: Stimmen geheim, ändern erlaubt, Gäste stimmen nicht") {
  Vote v;
  setup4(v);
  CHECK(v.vote(0, IDS[0], 8, uid(v, 1), 0) == VoteErr::NotVoting);  // noch keine Frage
  CHECK(v.next(0, 0, 1) == VoteErr::None);
  CHECK(cast(v, 0, 3, 0) == VoteErr::Guest);
  CHECK(v.vote(0, "zzzzzzzz", 8, uid(v, 0), 1) == VoteErr::NotPlayer);
  CHECK(v.vote(0, IDS[0], 8, 99, 1) == VoteErr::OutOfRange);
  CHECK(cast(v, 0, 0, 1) == VoteErr::None);
  CHECK(cast(v, 0, 0, 3) == VoteErr::None);  // umentschieden: Gast Lea
  CHECK_EQ(v.player(0).vote, 3);
  CHECK_EQ(v.votesCast(), 1);
  CHECK(!v.allIn());
  CHECK(v.reveal(0, 1, VoteBy::Button) == VoteErr::FewVotes);
  CHECK(cast(v, 0, 1, 1) == VoteErr::None);  // sich selbst wählen ist erlaubt
  CHECK(!v.allIn());
  CHECK(cast(v, 0, 2, 3) == VoteErr::None);
  CHECK(v.allIn());
}

TEST("Abstimmung: Auflösung zählt, mischt und vergibt Titel und Gespür") {
  Vote v;
  v.seed(42);
  setup4(v);
  v.next(0, 0, 7);
  cast(v, 0, 0, 3);
  cast(v, 0, 1, 3);
  cast(v, 0, 2, 0);
  CHECK(v.reveal(100, 1, VoteBy::Button) == VoteErr::None);
  CHECK(v.state() == VoteState::Reveal);
  CHECK(v.reveal(100, 1, VoteBy::Button) == VoteErr::Stale);
  CHECK_EQ(v.tally(3), 2);
  CHECK_EQ(v.tally(0), 1);
  CHECK_EQ(v.top(), 2);
  CHECK(v.isWinner(3) && !v.isWinner(0));
  CHECK(!v.unanimous());
  CHECK_EQ(v.orderLen(), 3);
  int n3 = 0;
  for (uint8_t k = 0; k < v.orderLen(); k++) n3 += v.order(k) == 3;
  CHECK_EQ(n3, 2);
  CHECK_EQ(v.player(3).wins, 1);
  CHECK_EQ(v.player(0).sense, 1);
  CHECK_EQ(v.player(1).streak, 1);
  CHECK_EQ(v.player(2).sense, 0);
  CHECK_EQ(v.player(2).streak, 0);
  CHECK_EQ(v.historyLen(), 1);
  CHECK_EQ(v.history(0).q, 7);
  CHECK_EQ(v.history(0).top, 2);
  CHECK_EQ(v.history(0).win[0], uid(v, 3));
  // Während der Auflösung: kein Beitritt, kein Entfernen, keine neue Frage
  CHECK(join(v, 200, 4, "Neu") == VoteErr::Busy);
  CHECK(v.remove(200, uid(v, 0)) == VoteErr::Busy);
  CHECK(v.next(200, 1, 8) == VoteErr::Busy);
  CHECK_EQ(v.revealMs(), app::VOTE_LEAD_MS + 3 * app::VOTE_STEP_MS + app::VOTE_FINALE_MS);
  v.tick(100 + v.revealMs() - 1);
  CHECK(v.state() == VoteState::Reveal);
  v.tick(100 + v.revealMs());
  CHECK(v.state() == VoteState::Result);
  // Runde 2: einstimmig, Serie wächst, Gleichstand-freie Mehrheit
  CHECK(v.next(9000, 1, 8) == VoteErr::None);
  CHECK_EQ(v.player(0).vote, -1);
  cast(v, 9000, 0, 1);
  cast(v, 9000, 1, 1);
  cast(v, 9000, 2, 1);
  CHECK(v.reveal(9100, 2, VoteBy::Button) == VoteErr::None);
  CHECK(v.unanimous());
  CHECK_EQ(v.unanimousCount(), 1);
  CHECK_EQ(v.player(0).streak, 2);
  CHECK_EQ(v.player(0).best, 2);
  CHECK_EQ(v.player(2).streak, 1);
  CHECK_EQ(v.player(1).wins, 1);
}

TEST("Abstimmung: Gleichstand – alle mit den meisten Stimmen gewinnen") {
  Vote v;
  setup4(v);
  v.next(0, 0, 1);
  cast(v, 0, 0, 1);
  cast(v, 0, 1, 0);
  v.reveal(0, 1, VoteBy::Button);
  CHECK(v.isWinner(0) && v.isWinner(1));
  CHECK_EQ(v.player(0).wins, 1);
  CHECK_EQ(v.player(1).wins, 1);
  CHECK_EQ(v.player(0).sense, 1);  // Stimme für einen der Sieger zählt als Mehrheit
  CHECK(v.history(0).win[0] && v.history(0).win[1]);
  CHECK_EQ(v.history(0).win[2], 0);
}

TEST("Abstimmung: alle drin → Trommelwirbel, Zug oder Zeit lösen auf") {
  Vote v;
  setup4(v);
  v.next(0, 0, 1);
  cast(v, 0, 0, 1);
  CHECK(!v.onPullStarted(10));  // noch nicht alle
  cast(v, 1000, 1, 0);
  cast(v, 1000, 2, 0);
  CHECK(v.allIn());
  CHECK(v.autoInMs(1000) == app::VOTE_AUTO_MS);
  v.tick(1000 + app::VOTE_AUTO_MS - 1);
  CHECK(v.state() == VoteState::Voting);
  v.tick(1000 + app::VOTE_AUTO_MS);
  CHECK(v.state() == VoteState::Reveal);
  CHECK(v.revealBy() == VoteBy::Auto);

  Vote w;
  setup4(w);
  w.next(0, 0, 1);
  cast(w, 0, 0, 1);
  cast(w, 0, 1, 0);
  cast(w, 0, 2, 0);
  VoteSettingsPatch p;
  p.hasPullReveal = true;
  p.pullReveal = false;
  CHECK(w.applySettings(0, p) == VoteErr::None);
  CHECK(!w.onPullStarted(10));
  p.pullReveal = true;
  w.applySettings(0, p);
  CHECK(w.onPullStarted(10));
  CHECK(w.revealBy() == VoteBy::Pull);
  CHECK(!w.onPullStarted(20));
}

TEST("Abstimmung: Spieler kommt dazu oder geht während der Abstimmung") {
  Vote v;
  setup4(v);
  v.next(0, 0, 1);
  cast(v, 0, 0, 3);  // Mia → Lea
  cast(v, 0, 1, 2);  // Tom → Ali
  cast(v, 0, 2, 3);  // Ali → Lea
  v.tick(0);
  CHECK(v.allIn());
  CHECK(join(v, 10, 4, "Ben") == VoteErr::None);  // Ben muss noch abstimmen
  v.tick(10);
  CHECK(!v.allIn());
  CHECK(v.autoInMs(10) == 0);
  CHECK(v.remove(20, uid(v, 2)) == VoteErr::None);  // Ali geht: Toms Stimme verfällt, Index von Lea rückt auf
  CHECK_EQ(v.playerCount(), 4);
  CHECK_EQ(v.player(1).vote, -1);
  CHECK_EQ(v.player(0).vote, 2);
  CHECK(!strcmp(v.player(2).name, "Lea"));
  CHECK(v.remove(20, 200) == VoteErr::None);  // unbekannt: nichts
  for (int i = 0; i < 4; i++) v.remove(30, uid(v, 0));
  CHECK(v.state() == VoteState::Off);
}

TEST("Abstimmung: Gehen nach dem Ergebnis zieht die Blöcke mit") {
  Vote v;
  setup4(v);
  v.next(0, 0, 1);
  cast(v, 0, 0, 3);
  cast(v, 0, 1, 0);
  cast(v, 0, 2, 3);
  v.reveal(0, 1, VoteBy::Button);
  v.tick(v.revealMs());
  CHECK(v.state() == VoteState::Result);
  CHECK(v.remove(v.revealMs(), uid(v, 0)) == VoteErr::None);  // Mia (1 Stimme) geht
  CHECK_EQ(v.orderLen(), 2);
  CHECK_EQ(v.tally(2), 2);  // Lea ist jetzt Index 2
  CHECK(v.isWinner(2));
  CHECK(v.state() == VoteState::Result);
}

TEST("Abstimmung: Ring zeigt, wer abgestimmt hat, nicht für wen") {
  Vote v;
  setup4(v);
  Rgb px[app::LED_COUNT];
  CHECK(v.render(5000, 255, false, px));
  CHECK(!v.render(5000, 255, true, px));  // Lobby: laufender Zug hat Vorrang
  v.next(5000, 0, 1);
  cast(v, 5000, 0, 1);
  CHECK(v.render(9000, 255, false, px));
  uint8_t f0, c0, f1, c1;
  v.segment(0, &f0, &c0);
  v.segment(1, &f1, &c1);
  const Rgb a = px[f0 + 1], b = px[f1 + 1];
  CHECK((int)a.r + a.g + a.b > 2 * ((int)b.r + b.g + b.b));  // Mia hat gestimmt, Tom noch nicht
  CHECK(frameCurrentMa(px) <= app::LED_CURRENT_LIMIT_MA);
  CHECK(v.render(9000, 0, false, px));
  for (uint16_t i = 0; i < app::LED_COUNT; i++) CHECK(px[i] == (Rgb{0, 0, 0}));
}

TEST("Abstimmung: Auflösung füllt Blöcke nach Anteil, Ergebnis atmet beim Sieger") {
  Vote v;
  setup4(v);
  v.next(0, 0, 1);
  cast(v, 0, 0, 3);
  cast(v, 0, 1, 3);
  cast(v, 0, 2, 0);
  v.reveal(1000, 1, VoteBy::Button);
  Rgb px[app::LED_COUNT];
  CHECK(v.render(1000 + app::VOTE_LEAD_MS - 1, 255, true, px));  // Auflösung zeigt auch während eines Zugs
  // Nach allen Stimmen: Lea hat 2/3 des Rings, Mia 1/3, lückenlos
  v.render(1000 + app::VOTE_LEAD_MS + 3 * app::VOTE_STEP_MS - 1, 255, false, px);
  int lit = 0;
  for (uint16_t i = 0; i < app::LED_COUNT; i++) lit += (px[i].r + px[i].g + px[i].b) > 0;
  CHECK_EQ(lit, (int)app::LED_COUNT);
  v.tick(1000 + v.revealMs());
  CHECK(v.state() == VoteState::Result);
  CHECK(v.render(1000 + v.revealMs() + 10, 255, true, px));
  // Mias Block (erste 8 LEDs) gedimmt, Leas hell
  CHECK((int)px[2].r + px[2].g + px[2].b < (int)px[20].r + px[20].g + px[20].b);
  CHECK(frameCurrentMa(px) <= app::LED_CURRENT_LIMIT_MA);
}

TEST("Abstimmung: Rückblick behält die letzten Fragen, schläft nach 15 min") {
  Vote v;
  setup4(v);
  uint32_t now = 0;
  for (uint32_t r = 0; r < app::VOTE_HISTORY + 5u; r++) {
    CHECK(v.next(now, r, (uint16_t)r) == VoteErr::None);
    cast(v, now, 0, 1);
    cast(v, now, 1, 0);
    CHECK(v.reveal(now, r + 1, VoteBy::Button) == VoteErr::None);
    now += v.revealMs();
    v.tick(now);
  }
  CHECK_EQ(v.historyLen(), app::VOTE_HISTORY);
  CHECK_EQ(v.history(0).q, 5);
  CHECK_EQ(v.history(app::VOTE_HISTORY - 1).q, app::VOTE_HISTORY + 4);
  const uint32_t lastAct = now - v.revealMs();  // letzte Aktion: Auflösen
  v.tick(lastAct + app::VOTE_SLEEP_MS - 1);
  CHECK(!v.asleep());
  v.tick(lastAct + app::VOTE_SLEEP_MS);
  CHECK(v.asleep());
  Rgb px[app::LED_COUNT];
  CHECK(!v.render(now + app::VOTE_SLEEP_MS, 255, false, px));
  v.wake(now + app::VOTE_SLEEP_MS + 1);
  CHECK(!v.asleep());
  v.end();
  CHECK(v.state() == VoteState::Off);
  CHECK_EQ(v.playerCount(), 0);
}

TEST("Abstimmung: eigene Fragen und Einstellungen prüfen") {
  Vote v;
  uint16_t id = 0;
  CHECK(v.addQuestion(0, "ab", 2) == VoteErr::InvalidQuestion);
  CHECK(v.addQuestion(0, "eher im Lotto gewinnen", 22, &id) == VoteErr::None);
  CHECK(id >= 1 && id < app::VOTE_Q_MAX - app::VOTE_OWN_BASE + 1);
  CHECK_EQ(v.questionCount(), 1);
  for (int i = 1; i < app::VOTE_MAX_QUESTIONS; i++) CHECK(v.addQuestion(0, "noch eine", 9) == VoteErr::None);
  CHECK(v.addQuestion(0, "zu viel", 7) == VoteErr::QuestionsFull);
  v.removeQuestion(0, id);
  CHECK_EQ(v.questionCount(), app::VOTE_MAX_QUESTIONS - 1);
  CHECK(v.addQuestion(0, "wieder Platz", 12, &id) == VoteErr::None);
  for (uint8_t i = 0; i + 1 < v.questionCount(); i++) CHECK(v.ownQuestion(i).id != id);
  VoteSettingsPatch p;
  CHECK(v.applySettings(0, p) == VoteErr::EmptyPatch);
  p.hasCats = true;
  p.cats = 0;
  CHECK(v.applySettings(0, p) == VoteErr::OutOfRange);
  p.cats = 3;
  p.hasOpen = true;
  p.open = true;
  CHECK(v.applySettings(0, p) == VoteErr::None);
  CHECK(v.settings().open);
  CHECK_EQ(v.settings().cats, 3);
}

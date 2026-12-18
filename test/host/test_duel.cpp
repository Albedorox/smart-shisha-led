#include <cstring>

#include "app_config.h"
#include "duel.h"
#include "pull_detector.h"
#include "test.h"

namespace {

DuelErr start(Duel& d, uint32_t now, const char* a = "Mia", const char* b = "Tom", int32_t ca = -1, int32_t cb = -1,
              int32_t rounds = app::DUEL_DEFAULT_ROUNDS) {
  return d.start(now, a, strlen(a), b, strlen(b), ca, cb, rounds);
}

// Ein Zug mit Abweichung errMs vom Ziel; danach Ergebnis abwarten. Rückgabe: neue Zeit.
uint32_t pull(Duel& d, uint32_t now, int32_t errMs, uint32_t seq) {
  const uint32_t ms = (uint32_t)((int32_t)d.targetMs() + errMs);
  CHECK(d.state() == DuelState::Ready);
  CHECK(d.onPullStarted(now, seq, now));
  CHECK(d.state() == DuelState::Pulling);
  now += ms;
  CHECK(d.onPullCompleted(now, seq, ms));
  CHECK(d.state() == DuelState::Scored);
  now += app::DUEL_SCORE_MS;
  d.tick(now);
  return now;
}

uint32_t frameCurrentMa(const Rgb* px) {
  uint32_t s = 0;
  for (uint16_t i = 0; i < app::LED_COUNT; i++) s += (uint32_t)px[i].r + px[i].g + px[i].b;
  return s * app::LED_MA_PER_CHANNEL / 255;
}

}  // namespace

TEST("Duell: Punkte nach Genauigkeit, nie nach Dauer") {
  CHECK_EQ(Duel::pointsFor(0), 3);
  CHECK_EQ(Duel::pointsFor(app::DUEL_HIT3_MS), 3);
  CHECK_EQ(Duel::pointsFor(app::DUEL_HIT3_MS + 1), 2);
  CHECK_EQ(Duel::pointsFor(app::DUEL_HIT2_MS + 1), 1);
  CHECK_EQ(Duel::pointsFor(app::DUEL_HIT1_MS + 1), 0);
  CHECK_EQ(Duel::pointsFor(60000), 0);  // ewig ziehen bringt nichts
}

TEST("Duell: Start prüft Namen, Farben und Runden") {
  Duel d;
  CHECK(d.state() == DuelState::Off);
  CHECK(start(d, 0, "", "Tom") == DuelErr::InvalidName);
  CHECK(start(d, 0, "Mia", "mia") == DuelErr::NameTaken);
  CHECK(start(d, 0, "Mia", "Tom", 3, 3) == DuelErr::ColorTaken);
  CHECK(start(d, 0, "Mia", "Tom", 8, 1) == DuelErr::OutOfRange);
  CHECK(start(d, 0, "Mia", "Tom", -1, -1, 2) == DuelErr::OutOfRange);
  CHECK(start(d, 0, "Mia", "Tom", -1, -1, 8) == DuelErr::OutOfRange);
  CHECK(d.state() == DuelState::Off);
  // nur B wählt die Standardfarbe von A: A weicht aus
  CHECK(start(d, 0, "Mia", "Tom", -1, 0) == DuelErr::None);
  CHECK(d.player(0).color != d.player(1).color);
  CHECK_EQ(d.player(1).color, 0);
  CHECK(start(d, 0, "Mia", "Tom") == DuelErr::None);
  CHECK(d.state() == DuelState::Ready);
  CHECK_EQ(d.round(), 1);
  CHECK_EQ(d.side(), 0);
  CHECK(d.targetMs() >= app::DUEL_TARGET_MIN_MS);
  CHECK(d.targetMs() <= app::DUEL_TARGET_MIN_MS + (app::DUEL_TARGET_STEPS - 1) * app::DUEL_TARGET_STEP_MS);
  CHECK_EQ(d.targetMs() % app::DUEL_TARGET_STEP_MS, 0);
  CHECK(d.ownsRing());
}

TEST("Duell: abwechselnd, Startspieler wechselt je Runde, Ziel gilt für beide") {
  Duel d;
  d.seed(42);
  uint32_t now = 1000, seq = 0;
  CHECK(start(d, now) == DuelErr::None);
  for (uint8_t r = 1; r <= 3; r++) {
    CHECK_EQ(d.round(), r);
    const uint8_t first = d.side();
    CHECK_EQ(first, (r - 1) % 2);
    const uint16_t target = d.targetMs();
    now = pull(d, now, 1000, ++seq);  // daneben: 0 Punkte, Duell geht weiter
    CHECK_EQ(d.side(), first ^ 1);
    CHECK_EQ(d.targetMs(), target);
    now = pull(d, now, -1000, ++seq);
  }
  CHECK_EQ(d.turnCount(), 6);
  CHECK_EQ(d.pos(), 0);
}

TEST("Duell: Genauigkeit schiebt die Wolke, Ende nach Runde bei Heimat") {
  Duel d;
  uint32_t now = 0, seq = 0;
  CHECK(start(d, now) == DuelErr::None);
  now = pull(d, now, 50, ++seq);    // A: 3 Punkte
  CHECK_EQ(d.pos(), 3);
  now = pull(d, now, -300, ++seq);  // B: 2
  CHECK_EQ(d.pos(), 1);
  CHECK(d.state() == DuelState::Ready);
  now = pull(d, now, 0, ++seq);     // Runde 2: B fängt an, 3 → −2
  CHECK_EQ(d.pos(), -2);
  now = pull(d, now, 600, ++seq);   // A: 1 → −1
  now = pull(d, now, 2000, ++seq);  // Runde 3: A, 0
  now = pull(d, now, -100, ++seq);  // B 3 → −4
  CHECK_EQ(d.pos(), -4);
  CHECK(d.state() == DuelState::Ready);
  now = pull(d, now, 0, ++seq);     // Runde 4: B 3 → −7, erst nach A's Antwort entschieden
  CHECK(d.state() == DuelState::Ready);
  now = pull(d, now, 5000, ++seq);  // A: 0
  CHECK(d.state() == DuelState::Over);
  CHECK_EQ(d.winner(), 1);
  CHECK_EQ(d.player(1).points, 2 + 3 + 3 + 3);
  CHECK_EQ(d.player(1).hits, 3);
  CHECK_EQ(d.player(0).points, 3 + 1);
  CHECK(!d.onPullStarted(now, ++seq, now));  // nach dem Ende zählt kein Zug
}

TEST("Duell: Gleichstand → Entscheidungsrunden, dann unentschieden") {
  Duel d;
  uint32_t now = 0, seq = 0;
  CHECK(start(d, now, "Mia", "Tom", -1, -1, 3) == DuelErr::None);
  for (int i = 0; i < 6; i++) now = pull(d, now, 0, ++seq);
  CHECK(d.state() == DuelState::Ready);  // 3 Runden 0:0 → Entscheidungsrunde
  CHECK_EQ(d.round(), 4);
  for (int i = 0; i < 4; i++) now = pull(d, now, 0, ++seq);
  CHECK(d.state() == DuelState::Over);
  CHECK_EQ(d.winner(), -1);
  CHECK_EQ(d.turnCount(), 10);
  // Revanche: andere Seite fängt an, Punkte auf null
  CHECK(d.rematch(now) == DuelErr::None);
  CHECK(d.state() == DuelState::Ready);
  CHECK_EQ(d.side(), 1);
  CHECK_EQ(d.turnCount(), 0);
  CHECK_EQ(d.player(0).points, 0);
  CHECK(d.rematch(now) == DuelErr::NotOver);
}

TEST("Duell: Höchstzahl Züge passt in den Speicher") {
  Duel d;
  uint32_t now = 0, seq = 0;
  CHECK(start(d, now, "Mia", "Tom", -1, -1, app::DUEL_MAX_ROUNDS) == DuelErr::None);
  int n = 0;
  while (d.state() == DuelState::Ready && n < 100) {
    now = pull(d, now, 0, ++seq);
    n++;
  }
  CHECK(d.state() == DuelState::Over);
  CHECK_EQ(n, app::DUEL_MAX_TURNS);
  CHECK_EQ(d.turnCount(), app::DUEL_MAX_TURNS);
}

TEST("Duell: fremde Züge, Zählt-nicht und Zeitüberschreitung") {
  Duel d;
  uint32_t now = 0;
  CHECK(start(d, now) == DuelErr::None);
  CHECK(!d.onPullCompleted(now, 5, 2000));  // ohne Beginn nichts
  CHECK(d.onPullStarted(now, 5, now));
  CHECK(!d.onPullStarted(now, 6, now));     // läuft schon
  CHECK(!d.onPullCompleted(now + 10, 4, 2000));
  CHECK(d.onPullCompleted(now + 2000, 5, d.targetMs()));
  CHECK_EQ(d.pos(), 3);
  CHECK(d.redo(now + 2100, 2) == DuelErr::Stale);
  CHECK(d.redo(now + 2100, 1) == DuelErr::None);
  CHECK_EQ(d.pos(), 0);
  CHECK_EQ(d.turnCount(), 0);
  CHECK_EQ(d.player(0).points, 0);
  CHECK(d.state() == DuelState::Ready);
  CHECK_EQ(d.side(), 0);  // dieselbe Person noch mal
  CHECK(d.redo(now + 2200, 0) == DuelErr::Stale);
  // Zug ohne Ende (Sensor hat ihn verworfen): nach der Frist wieder bereit
  now = 10000;
  CHECK(d.onPullStarted(now, 7, now));
  d.tick(now + app::DUEL_PULL_TIMEOUT_MS - 1);
  CHECK(d.state() == DuelState::Pulling);
  d.tick(now + app::DUEL_PULL_TIMEOUT_MS);
  CHECK(d.state() == DuelState::Ready);
}

TEST("Duell: Zugbeginn nicht vor „bereit“ zurückdatiert") {
  Duel d;
  CHECK(start(d, 5000) == DuelErr::None);
  CHECK(d.onPullStarted(5200, 1, 4500));
  CHECK_EQ(d.pullElapsed(5200), 200);
  Duel e;
  CHECK(start(e, 5000) == DuelErr::None);
  CHECK(e.onPullStarted(5800, 1, 5300));
  CHECK_EQ(e.pullElapsed(5800), 500);
}

TEST("Duell: Schlafen nach 15 min, Aufwecken, Beenden") {
  Duel d;
  CHECK(start(d, 0) == DuelErr::None);
  d.tick(app::DUEL_SLEEP_MS - 1);
  CHECK(!d.asleep());
  d.tick(app::DUEL_SLEEP_MS);
  CHECK(d.asleep());
  CHECK(!d.ownsRing());
  Rgb px[app::LED_COUNT];
  CHECK(!d.render(app::DUEL_SLEEP_MS, 255, px));
  CHECK(!d.onPullStarted(app::DUEL_SLEEP_MS + 5, 1, app::DUEL_SLEEP_MS + 5));
  d.wake(app::DUEL_SLEEP_MS + 10);
  CHECK(!d.asleep());
  CHECK(d.ownsRing());
  d.end();
  CHECK(d.state() == DuelState::Off);
  CHECK(!d.render(0, 255, px));
  CHECK(d.rematch(0) == DuelErr::NotOff);
}

TEST("Duell: Ring zeigt Wolke, Zielzeit und bleibt unter der Stromgrenze") {
  Duel d;
  CHECK(start(d, 0, "Mia", "Tom", 0, 5) == DuelErr::None);  // Rot gegen Blau
  Rgb px[app::LED_COUNT];
  CHECK(d.render(100, 255, px));
  // Wolke in der Mitte (LED 0): weißlich, also alle Kanäle an
  CHECK(px[0].r > 0 && px[0].g > 0 && px[0].b > 0);
  // links Rot (A), rechts Blau (B)
  CHECK(px[20].r > px[20].b);
  CHECK(px[4].b > px[4].r);
  // Zielzeit am unteren Bogen von A's Seite (LED 17 abwärts), nicht auf B's Seite
  const int n = d.targetMs() / 500;
  CHECK(px[17].r > 0);
  CHECK(px[17 - n + 1].r > 0);
  CHECK_EQ(px[7].r + px[7].g + px[7].b, 0);
  for (uint32_t t = 0; t < 30000; t += 37) {
    CHECK(d.render(t, 255, px));
    CHECK(frameCurrentMa(px) <= app::LED_CURRENT_LIMIT_MA);
  }
  // nach einem Treffer von A wandert die Wolke nach links
  CHECK(d.onPullStarted(1000, 1, 1000));
  CHECK(d.onPullCompleted(1000 + d.targetMs(), 1, d.targetMs()));
  const uint32_t t0 = 1000 + d.targetMs();
  CHECK(d.render(t0 + 3000, 255, px));
  const int cloudLed = 24 - 3;
  CHECK(px[cloudLed].g > 0 && px[cloudLed].b > 0);  // weiß auf Rot
  CHECK(px[0].b > px[0].r);                         // Mitte jetzt Gebiet von B
}

TEST("Zugerkennung: activeMs ohne Nachlaufzeit") {
  PullDetector det;
  uint32_t now = 0;
  for (; now < 2000; now += 10) det.evaluate(now, now, now >= 500 && now < 1700, false, 1000);
  for (; now < 4000; now += 10) det.evaluate(now, now, false, false, 1000);
  PullRecord r;
  CHECK(det.takeCompletedPull(&r));
  CHECK_NEAR(r.activeMs, 1190, 20);
  CHECK_NEAR(r.durationMs, 2190, 20);
}

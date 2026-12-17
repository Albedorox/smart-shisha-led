#include <cstring>
#include <string>

#include "app_config.h"
#include "roulette.h"
#include "test.h"

namespace {

const char* ID[] = {"aaaaaaa1", "bbbbbbb2", "ccccccc3", "ddddddd4", "eeeeeee5", "fffffff6", "ggggggg7", "hhhhhhh8",
                    "iiiiiii9"};

RouErr join(Roulette& r, uint32_t now, const char* id, const char* name, int32_t color = -1, bool guest = false) {
  return r.join(now, id, strlen(id), name, strlen(name), guest, color);
}
RouErr leave(Roulette& r, uint32_t now, const char* id) { return r.leave(now, id, strlen(id)); }
RouErr addCard(Roulette& r, uint32_t now, const std::string& t, uint16_t* id = nullptr) {
  return r.addCard(now, t.data(), t.size(), id);
}

// Spiel mit n Spielern; Rückgabe: Zeitpunkt nach dem Beitritt
uint32_t game(Roulette& r, uint8_t n, uint32_t now = 1000) {
  const char* names[] = {"Anna", "Ben", "Cem", "Dana", "Eli", "Fynn", "Gül", "Hans", "Ida"};
  for (uint8_t i = 0; i < n; i++) CHECK(join(r, now, ID[i], names[i]) == RouErr::None);
  return now;
}

// Dreht und lässt das Rad auslaufen; Rückgabe: Zeitpunkt des Ergebnisses
uint32_t spinToResult(Roulette& r, uint32_t now) {
  CHECK(r.spin(now, RouBy::Button) == RouErr::None);
  const uint32_t end = now + r.lastSpin().durationMs;
  r.tick(end - 1);
  CHECK(r.state() == RouState::Spinning);
  r.tick(end);
  CHECK(r.state() == RouState::Result);
  return end;
}

uint32_t frameCurrentMa(const Rgb* px) {
  uint32_t s = 0;
  for (uint16_t i = 0; i < app::LED_COUNT; i++) s += (uint32_t)px[i].r + px[i].g + px[i].b;
  return s * app::LED_MA_PER_CHANNEL / 255;
}

int brightest(const Rgb* px) {
  int best = 0;
  uint32_t bv = 0;
  for (int i = 0; i < (int)app::LED_COUNT; i++) {
    const uint32_t v = (uint32_t)px[i].r + px[i].g + px[i].b;
    if (v > bv) { bv = v; best = i; }
  }
  return best;
}

}  // namespace

TEST("Roulette: Beitritt prüft ID, Name und Platz") {
  Roulette r;
  CHECK(r.state() == RouState::Off);
  CHECK(join(r, 0, "kurz", "Anna") == RouErr::InvalidId);
  CHECK(join(r, 0, "AAAAAAA1", "Anna") == RouErr::InvalidId);   // nur Kleinbuchstaben
  CHECK(join(r, 0, "aaaa-aa1", "Anna") == RouErr::InvalidId);
  CHECK(join(r, 0, "aaaaaaa12", "Anna") == RouErr::InvalidId);
  CHECK(join(r, 0, ID[0], "") == RouErr::InvalidName);
  CHECK(join(r, 0, ID[0], "   ") == RouErr::InvalidName);
  CHECK(join(r, 0, ID[0], "Anna\x01") == RouErr::InvalidName);
  CHECK(join(r, 0, ID[0], "\xC0\x80") == RouErr::InvalidName);
  CHECK(join(r, 0, ID[0], std::string(25, 'x').c_str()) == RouErr::InvalidName);
  CHECK(join(r, 0, ID[0], "Anna", 8) == RouErr::OutOfRange);
  CHECK(join(r, 0, ID[0], "Anna", -2) == RouErr::OutOfRange);
  CHECK_EQ(r.playerCount(), 0);
  CHECK(r.state() == RouState::Off);
  const uint32_t v = r.version();
  CHECK(join(r, 0, ID[0], "  Anna  ") == RouErr::None);
  CHECK(r.version() > v);
  CHECK(r.state() == RouState::Ready);
  CHECK(std::string(r.player(0).name) == "Anna");
  CHECK(join(r, 0, ID[1], "ANNA") == RouErr::NameTaken);
  CHECK(join(r, 0, ID[1], "Änna") == RouErr::None);  // Umlaut ist ein anderer Name
  CHECK(join(r, 0, ID[2], "Gast", -1, true) == RouErr::None);
  CHECK(r.player(2).guest);
  CHECK(!r.player(0).guest);
}

TEST("Roulette: höchstens 8 Spieler, Farben verschieden in fester Reihenfolge") {
  Roulette r;
  game(r, 8);
  CHECK(join(r, 0, ID[8], "Ida") == RouErr::Full);
  const uint8_t order[] = {0, 5, 3, 2, 6, 4, 1, 7};
  for (uint8_t i = 0; i < 8; i++) CHECK_EQ(r.player(i).color, order[i]);
  // Frei gewordene Farbe wird wieder vergeben
  CHECK(leave(r, 0, ID[1]) == RouErr::None);
  CHECK(join(r, 0, ID[8], "Ida") == RouErr::None);
  CHECK_EQ(r.player(7).color, 5);
}

TEST("Roulette: Name und Farbe ändern mit derselben ID") {
  Roulette r;
  game(r, 2);
  CHECK(join(r, 0, ID[0], "Anni", 1) == RouErr::None);
  CHECK_EQ(r.playerCount(), 2);
  CHECK(std::string(r.player(0).name) == "Anni");
  CHECK_EQ(r.player(0).color, 1);
  CHECK(join(r, 0, ID[0], "Anni", 5) == RouErr::ColorTaken);  // Ben hat Blau
  CHECK(join(r, 0, ID[0], "Ben") == RouErr::NameTaken);
  CHECK(join(r, 0, ID[0], "anni") == RouErr::None);            // eigener Name, andere Schreibweise
  CHECK(join(r, 0, ID[2], "Cem", 1) == RouErr::ColorTaken);
}

TEST("Roulette: Segmente teilen den Ring lückenlos und gleichmäßig") {
  for (uint8_t n = 1; n <= app::ROU_MAX_PLAYERS; n++) {
    Roulette r;
    game(r, n);
    uint8_t expect = 0, mn = 255, mx = 0;
    for (uint8_t i = 0; i < n; i++) {
      uint8_t f, c;
      r.segment(i, &f, &c);
      CHECK_EQ(f, expect);
      expect = (uint8_t)(f + c);
      mn = c < mn ? c : mn;
      mx = c > mx ? c : mx;
    }
    CHECK_EQ(expect, app::LED_COUNT);
    CHECK(mx - mn <= 1);
    CHECK(mn >= 3);
  }
}

TEST("Roulette: Drehen braucht 2 Spieler, endet im Segment des Gewinners") {
  Roulette r;
  r.seed(42);
  CHECK(r.spin(0, RouBy::Button) == RouErr::TooFew);
  game(r, 1);
  CHECK(r.spin(0, RouBy::Button) == RouErr::TooFew);
  CHECK(join(r, 0, ID[1], "Ben") == RouErr::None);
  uint32_t now = 5000;
  for (int round = 0; round < 200; round++) {
    if (round == 50) CHECK(join(r, now, ID[2], "Cem") == RouErr::None);
    if (round == 120) {
      for (uint8_t i = 3; i < 8; i++) CHECK(join(r, now, ID[i], std::string(1, (char)('K' + i)).c_str()) == RouErr::None);
    }
    const uint8_t from = r.ballLed();
    CHECK(r.spin(now, RouBy::Button) == RouErr::None);
    const RouSpin& s = r.lastSpin();
    CHECK_EQ(s.fromLed, from);
    CHECK(s.durationMs >= app::ROU_SPIN_MIN_MS && s.durationMs <= app::ROU_SPIN_MIN_MS + app::ROU_SPIN_VAR_MS);
    CHECK(s.turns == 3 || s.turns == 4);
    const int w = r.winnerIndex();
    CHECK(w >= 0);
    uint8_t f, c;
    r.segment((uint8_t)w, &f, &c);
    CHECK(s.toLed >= f && s.toLed < f + c);
    if (c >= 3) CHECK(s.toLed > f && s.toLed < f + c - 1);  // nicht am Rand
    CHECK(r.spin(now, RouBy::Button) == RouErr::Busy);
    now += s.durationMs;
    r.tick(now);
    CHECK(r.state() == RouState::Result);
    CHECK_EQ(r.ballLed(), s.toLed);
    CHECK(r.spin(now, RouBy::Button) == RouErr::RoundOpen);
    CHECK(r.done(now, s.seq) == RouErr::None);
    CHECK(r.state() == RouState::Ready);
    now += 1000;
  }
}

TEST("Roulette: Ring zeigt am Ende des Drehens die Ziel-LED am hellsten") {
  Roulette r;
  r.seed(7);
  game(r, 4);
  Rgb px[app::LED_COUNT];
  for (int k = 0; k < 30; k++) {
    const uint32_t now = 100000 + k * 20000;
    CHECK(r.spin(now, RouBy::Button) == RouErr::None);
    const RouSpin s = r.lastSpin();
    CHECK(r.render(now + s.durationMs - 1, 128, false, px));
    CHECK_EQ(brightest(px), s.toLed);
    CHECK(r.render(now, 128, true, px));  // drehendes Rad hat Vorrang vor dem Zuglicht
    CHECK_EQ(brightest(px), s.fromLed);
    r.tick(now + s.durationMs);
    CHECK(r.done(now + s.durationMs, s.seq) == RouErr::None);
  }
}

TEST("Roulette: Statistik, Erledigt und Joker") {
  Roulette r;
  r.seed(3);
  uint32_t now = game(r, 3);
  now = spinToResult(r, now);
  const int w = r.winnerIndex();
  const uint32_t seq = r.lastSpin().seq;
  CHECK_EQ(r.player((uint8_t)w).picks, 1);
  CHECK_EQ(r.player((uint8_t)w).wait, 0);
  for (uint8_t i = 0; i < 3; i++) if ((int)i != w) CHECK_EQ(r.player(i).wait, 2);
  const uint32_t card = r.cardNo();
  CHECK(r.joker(now, seq + 1) == RouErr::Stale);
  CHECK(r.joker(now, seq) == RouErr::None);
  CHECK_EQ(r.cardNo(), card + 1);
  CHECK(r.state() == RouState::Result);
  CHECK(r.joker(now, seq) == RouErr::NoJokers);  // Standard: 1 Joker je Spieler
  CHECK(r.done(now, seq - 1) == RouErr::Stale);
  CHECK(r.done(now, seq) == RouErr::None);
  CHECK(r.done(now, seq) == RouErr::Stale);       // zweites Handy drückt auch
  CHECK_EQ(r.player((uint8_t)w).done, 1);
  CHECK_EQ(r.player((uint8_t)w).jokersUsed, 1);
  RouSettingsPatch p;
  p.hasJokers = true;
  p.jokers = 0;
  CHECK(r.applySettings(now, p) == RouErr::None);
  now = spinToResult(r, now);
  CHECK(r.joker(now, r.lastSpin().seq) == RouErr::NoJokers);
}

TEST("Roulette: Zug dreht nur, wenn bereit, wach, erlaubt und genug Spieler") {
  Roulette r;
  CHECK(!r.onPullStarted(0));
  game(r, 1);
  CHECK(!r.onPullStarted(0));
  CHECK(join(r, 0, ID[1], "Ben") == RouErr::None);
  CHECK(r.onPullStarted(100));
  CHECK(r.lastSpin().by == RouBy::Pull);
  CHECK(!r.onPullStarted(200));  // dreht schon
  const uint32_t end = 100 + r.lastSpin().durationMs;
  r.tick(end);
  CHECK(!r.onPullStarted(end + 10));  // Aufgabe offen
  CHECK(r.done(end, r.lastSpin().seq) == RouErr::None);
  RouSettingsPatch p;
  p.hasPullSpin = true;
  p.pullSpin = false;
  CHECK(r.applySettings(end, p) == RouErr::None);
  CHECK(!r.onPullStarted(end + 10));
  CHECK(r.spin(end + 10, RouBy::Button) == RouErr::None);  // Knopf geht trotzdem
}

TEST("Roulette: Fair senkt die Chance dessen, der gerade dran war") {
  for (int fair = 0; fair <= 1; fair++) {
    for (uint8_t n : {2, 4}) {
      Roulette r;
      r.seed(1234u + n);
      uint32_t now = game(r, n);
      RouSettingsPatch p;
      p.hasFair = true;
      p.fair = fair == 1;
      CHECK(r.applySettings(now, p) == RouErr::None);
      int last = -1, repeats = 0, picks[8] = {};
      const int rounds = 4000;
      for (int k = 0; k < rounds; k++) {
        now = spinToResult(r, now + 10);
        const int w = r.winnerIndex();
        picks[w]++;
        if (w == last) repeats++;
        last = w;
        CHECK(r.done(now, r.lastSpin().seq) == RouErr::None);
      }
      const double rep = (double)repeats / rounds;
      if (fair) CHECK(rep < (n == 2 ? 0.40 : 0.18));        // erwartet ≈ 0,33 bzw. ≈ 0,12
      else CHECK(rep > 1.0 / n - 0.05 && rep < 1.0 / n + 0.05);
      for (uint8_t i = 0; i < n; i++) CHECK(picks[i] > rounds / n * 0.8 && picks[i] < rounds / n * 1.2);
    }
  }
}

TEST("Roulette: Spieler gehen, Gewinner geht, Spiel endet") {
  Roulette r;
  r.seed(9);
  uint32_t now = game(r, 3);
  CHECK(r.spin(now, RouBy::Button) == RouErr::None);
  CHECK(leave(r, now, ID[0]) == RouErr::Busy);
  CHECK(join(r, now, ID[3], "Dana") == RouErr::Busy);
  CHECK(join(r, now, ID[0], "Anni") == RouErr::None);  // umbenennen geht
  now += r.lastSpin().durationMs;
  r.tick(now);
  const int w = r.winnerIndex();
  const char* winner = r.player((uint8_t)w).id;
  std::string other = ID[(w + 1) % 3];
  std::string win = winner;
  CHECK(leave(r, now, other.c_str()) == RouErr::None);
  CHECK(r.state() == RouState::Result);
  CHECK(r.winnerIndex() >= 0);
  CHECK(leave(r, now, win.c_str()) == RouErr::None);
  CHECK(r.state() == RouState::Ready);
  CHECK(r.winnerIndex() == -1);
  const uint32_t v = r.version();
  CHECK(leave(r, now, "zzzzzzz9") == RouErr::None);  // unbekannt: nichts passiert
  CHECK_EQ(r.version(), v);
  CHECK(leave(r, now, "x") == RouErr::InvalidId);
  CHECK_EQ(r.playerCount(), 1);
  CHECK(leave(r, now, r.player(0).id) == RouErr::None);
  CHECK(r.state() == RouState::Off);

  // Ende: Spieler weg, Karten und Einstellungen bleiben, Rundennummer läuft weiter
  game(r, 2, now);
  CHECK(addCard(r, now, "Sing ein Lied") == RouErr::None);
  RouSettingsPatch p;
  p.hasFair = true;
  p.fair = false;
  CHECK(r.applySettings(now, p) == RouErr::None);
  now = spinToResult(r, now);
  const uint32_t seq = r.lastSpin().seq;
  r.end();
  CHECK(r.state() == RouState::Off);
  CHECK_EQ(r.playerCount(), 0);
  CHECK_EQ(r.cardCount(), 1);
  CHECK(!r.settings().fair);
  Rgb px[app::LED_COUNT];
  CHECK(!r.render(now, 64, false, px));
  game(r, 2, now);
  CHECK_EQ(r.cardNo(), 0);
  now = spinToResult(r, now);
  CHECK_EQ(r.lastSpin().seq, seq + 1);
}

TEST("Roulette: schläft nach 15 min ohne Aktion, Aktion weckt") {
  Roulette r;
  uint32_t now = game(r, 2);
  Rgb px[app::LED_COUNT];
  CHECK(r.render(now, 64, false, px));
  r.tick(now + app::ROU_SLEEP_MS - 1);
  CHECK(!r.asleep());
  CHECK(r.sleepInMs(now + app::ROU_SLEEP_MS - 1) == 1);
  const uint32_t v = r.version();
  now += app::ROU_SLEEP_MS;
  r.tick(now);
  CHECK(r.asleep());
  CHECK(r.version() > v);
  CHECK(!r.ownsRing());
  CHECK(!r.render(now, 64, false, px));
  CHECK(!r.onPullStarted(now));
  r.wake(now + 5);
  CHECK(!r.asleep());
  CHECK(r.render(now + 5, 64, false, px));
  // Knopf weckt und dreht in einem
  r.tick(now + 5 + app::ROU_SLEEP_MS);
  CHECK(r.asleep());
  CHECK(r.spin(now + 6 + app::ROU_SLEEP_MS, RouBy::Button) == RouErr::None);
  CHECK(!r.asleep());
  // Ziehen allein zählt als Spielen
  now = now + 6 + app::ROU_SLEEP_MS + r.lastSpin().durationMs;
  r.tick(now);
  CHECK(r.done(now, r.lastSpin().seq) == RouErr::None);
  r.tick(now + app::ROU_SLEEP_MS - 10);
  CHECK(r.onPullStarted(now + app::ROU_SLEEP_MS - 10));
  r.tick(now + app::ROU_SLEEP_MS + 100);
  CHECK(!r.asleep());
}

TEST("Roulette: Ring – bereit, Zug hat Vorrang, Helligkeit 0, Stromgrenze") {
  Roulette r;
  Rgb px[app::LED_COUNT];
  CHECK(!r.render(0, 64, false, px));
  uint32_t now = game(r, 2);
  now += app::ROU_JOIN_FX_MS;
  CHECK(r.render(now, 255, false, px));
  CHECK(!r.render(now, 255, true, px));  // Zuglicht hat im Zustand Bereit Vorrang
  // Segment 0 (LED 0 … 11) rot, Segment 1 (12 … 23) blau
  CHECK(px[6].r > 0 && px[6].g == 0 && px[6].b == 0);
  CHECK(px[18].b > px[18].r);
  CHECK(r.render(now, 0, false, px));
  for (const Rgb& p : px) CHECK(p == (Rgb{0, 0, 0}));

  // Stromgrenze in allen Zuständen bei voller Helligkeit
  for (uint8_t i = 2; i < 8; i++) CHECK(join(r, now, ID[i], std::string(1, (char)('K' + i)).c_str()) == RouErr::None);
  CHECK(join(r, now, ID[0], "Anna", 4) == RouErr::ColorTaken);  // Türkis hat schon jemand
  for (int k = 0; k < 8; k++) {
    CHECK(r.spin(now, RouBy::Button) == RouErr::None);
    for (uint32_t t = 0; t < r.lastSpin().durationMs + 8000; t += 20) {
      r.tick(now + t);
      CHECK(r.render(now + t, 255, false, px));
      CHECK(frameCurrentMa(px) <= app::LED_CURRENT_LIMIT_MA + 5);
    }
    now += r.lastSpin().durationMs + 8000;
    CHECK(r.done(now, r.lastSpin().seq) == RouErr::None);
  }
}

TEST("Roulette: Ergebnis blinkt im Segment, dann atmet der ganze Ring") {
  Roulette r;
  r.seed(11);
  uint32_t now = game(r, 3);
  now = spinToResult(r, now);
  const int w = r.winnerIndex();
  uint8_t f, c;
  r.segment((uint8_t)w, &f, &c);
  const Rgb wc = rouColor(r.player((uint8_t)w).color);
  Rgb px[app::LED_COUNT];
  CHECK(r.render(now + 100, 255, true, px));  // auch während eines Zuges
  for (uint8_t i = 0; i < app::LED_COUNT; i++) {
    const bool in = i >= f && i < f + c;
    if (!in) CHECK(px[i] == (Rgb{0, 0, 0}));
    else CHECK(px[i].r + px[i].g + px[i].b > 0);
  }
  CHECK(r.render(now + 10000, 255, false, px));
  for (uint8_t i = 0; i < app::LED_COUNT; i++) {
    CHECK(px[i].r + px[i].g + px[i].b > 0);
    // Farbton des Gewinners: der stärkste Kanal stimmt
    const uint8_t mc = wc.r >= wc.g && wc.r >= wc.b ? 0 : wc.g >= wc.b ? 1 : 2;
    const uint8_t mp = px[i].r >= px[i].g && px[i].r >= px[i].b ? 0 : px[i].g >= px[i].b ? 1 : 2;
    CHECK_EQ(mp, mc);
  }
}

TEST("Roulette: Drehen über den millis()-Überlauf") {
  Roulette r;
  uint32_t now = 0xFFFFFFFFu - 2000;
  game(r, 2, now);
  CHECK(r.spin(now, RouBy::Button) == RouErr::None);
  const uint32_t end = now + r.lastSpin().durationMs;  // läuft über
  r.tick(end - 1);
  CHECK(r.state() == RouState::Spinning);
  CHECK_EQ(r.spinElapsed(end - 1), r.lastSpin().durationMs - 1);
  r.tick(end);
  CHECK(r.state() == RouState::Result);
  CHECK_EQ(r.resultElapsed(end + 500), 500);
}

TEST("Roulette: eigene Karten prüfen, hinzufügen, entfernen") {
  Roulette r;
  const uint32_t cv = r.cardsVersion();
  uint16_t id1 = 0, id2 = 0;
  CHECK(addCard(r, 0, "ab") == RouErr::InvalidCard);
  CHECK(addCard(r, 0, "  ab  ") == RouErr::InvalidCard);
  CHECK(addCard(r, 0, "") == RouErr::InvalidCard);
  CHECK(addCard(r, 0, "Zeile\nUmbruch") == RouErr::InvalidCard);
  CHECK(addCard(r, 0, "\xF0\x28\x8C\x28 kaputt") == RouErr::InvalidCard);
  CHECK(addCard(r, 0, std::string(101, 'x')) == RouErr::InvalidCard);
  CHECK_EQ(r.cardsVersion(), cv);
  CHECK(addCard(r, 0, std::string(100, 'x')) == RouErr::None);
  std::string emoji;
  for (int i = 0; i < 100; i++) emoji += "\xF0\x9F\x98\x80";  // 100 × 😀 = 400 Byte
  CHECK(addCard(r, 0, emoji, &id1) == RouErr::None);
  CHECK(std::string(r.card(1).text) == emoji);
  CHECK(addCard(r, 0, "  Wähle den nächsten Song  ", &id2) == RouErr::None);
  CHECK(std::string(r.card(2).text) == "Wähle den nächsten Song");
  CHECK(id2 == id1 + 1);
  CHECK_EQ(r.cardCount(), 3);
  CHECK(r.cardsVersion() == cv + 3);
  r.removeCard(0, id1);
  CHECK_EQ(r.cardCount(), 2);
  CHECK(r.card(1).id == id2);
  const uint32_t v = r.version();
  r.removeCard(0, id1);  // schon weg
  CHECK_EQ(r.version(), v);
  for (int i = 0; i < app::ROU_MAX_CARDS - 2; i++) CHECK(addCard(r, 0, "Karte " + std::to_string(i)) == RouErr::None);
  CHECK(addCard(r, 0, "noch eine") == RouErr::CardsFull);
}

TEST("Roulette: Einstellungen prüfen") {
  Roulette r;
  RouSettingsPatch p;
  CHECK(r.applySettings(0, p) == RouErr::EmptyPatch);
  p.hasJokers = true;
  p.jokers = 4;
  CHECK(r.applySettings(0, p) == RouErr::OutOfRange);
  p.jokers = -1;
  CHECK(r.applySettings(0, p) == RouErr::OutOfRange);
  p.jokers = 3;
  p.hasCats = true;
  p.cats = 0;
  CHECK(r.applySettings(0, p) == RouErr::OutOfRange);  // alles oder nichts
  CHECK_EQ(r.settings().jokers, app::ROU_DEFAULT_JOKERS);
  p.cats = 0x10000;
  CHECK(r.applySettings(0, p) == RouErr::OutOfRange);
  p.cats = 0x0005;
  CHECK(r.applySettings(0, p) == RouErr::None);
  CHECK_EQ(r.settings().jokers, 3);
  CHECK_EQ(r.settings().cats, 5);
  CHECK(r.settings().pullSpin);
  CHECK(r.settings().fair);
}

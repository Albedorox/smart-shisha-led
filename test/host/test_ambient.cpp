#include <cstring>

#include "ambient_fx.h"
#include "app_config.h"
#include "sim.h"
#include "test.h"

namespace {

constexpr uint16_t N = app::LED_COUNT;

uint32_t sumMa(const Rgb* px) {
  uint32_t s = 0;
  for (uint16_t i = 0; i < N; i++) s += ((uint32_t)px[i].r + px[i].g + px[i].b) * app::LED_MA_PER_CHANNEL;
  return s / 255;
}

}  // namespace

TEST("Dauereffekte: Namen hin und zurück") {
  for (uint8_t i = 0; i < AMBIENT_COUNT; i++) {
    Ambient e = Ambient::Rainbow;
    CHECK(ambientFromName(ambientName((Ambient)i), &e));
    CHECK(e == (Ambient)i);
  }
  Ambient e = Ambient::Fire;
  CHECK(!ambientFromName("strobe", &e));
  CHECK(!ambientFromName("", &e));
  CHECK(e == Ambient::Fire);
}

TEST("Dauereffekte: bewegen sich, leuchten, Helligkeit 0 ist dunkel") {
  for (uint8_t i = 0; i < AMBIENT_COUNT; i++) {
    AmbientFx fx;
    Rgb px[N], prev[N] = {};
    int changes = 0, lit = 0, frames = 0;
    for (uint32_t now = 0; now < 20000; now += 20) {
      fx.tick(now, 50);
      fx.render((Ambient)i, {255, 160, 60}, 64, px, N);
      changes += memcmp(px, prev, sizeof(px)) != 0;
      memcpy(prev, px, sizeof(px));
      bool any = false;
      for (const Rgb& p : px) any |= p.r || p.g || p.b;
      lit += any;
      frames++;
      fx.render((Ambient)i, {255, 160, 60}, 0, px, N);
      for (const Rgb& p : px) CHECK(p == (Rgb{0, 0, 0}));
    }
    CHECK(changes > 100);
    CHECK(lit > frames * 3 / 4);  // höchstens kurze dunkle Pausen (Feuerwerk)
  }
}

TEST("Dauereffekte: Stromgrenze bei voller Helligkeit und Weiß") {
  for (uint8_t i = 0; i < AMBIENT_COUNT; i++) {
    AmbientFx fx;
    Rgb px[N];
    for (uint32_t now = 0; now < 30000; now += 20) {
      fx.tick(now, 100);
      const color::Limited l = fx.render((Ambient)i, {255, 255, 255}, 255, px, N);
      CHECK(sumMa(px) <= app::LED_CURRENT_LIMIT_MA);
      CHECK(l.limited == (l.brightness < 255));
    }
  }
}

TEST("Dauereffekte: Tempo 25 halb, 50 normal, 100 vierfach, stetig steigend") {
  CHECK_EQ(ambient::speedFactor(25), 128);
  CHECK_EQ(ambient::speedFactor(50), 256);
  CHECK_EQ(ambient::speedFactor(75), 512);
  CHECK_EQ(ambient::speedFactor(100), 1024);
  for (uint8_t s = 1; s < 100; s++) CHECK(ambient::speedFactor(s) < ambient::speedFactor(s + 1));
  for (auto [speed, want] : {std::pair<int, int>{25, 5000}, {50, 10000}, {100, 40000}}) {
    AmbientFx fx;
    for (uint32_t now = 20; now <= 10000; now += 20) fx.tick(now, (uint8_t)speed);
    CHECK_EQ(fx.time(), want);
  }
}

TEST("Dauereffekte: kein Sprung nach Pause und beim millis()-Überlauf") {
  AmbientFx fx;
  fx.tick(20, 50);
  const uint32_t t = fx.time();
  fx.tick(60000, 50);
  CHECK_EQ(fx.time() - t, 100);
  AmbientFx o;
  o.tick(0xFFFFFFF0u, 50);
  const uint32_t a = o.time();
  o.tick(4, 50);
  CHECK_EQ(o.time() - a, 20);
}

TEST("Bouncing Balls: Aufprall unten, höchster Punkt oben, links und rechts gleich") {
  Rgb px[N];
  bool top = false, bottom = false;
  for (uint32_t t = 0; t < 12000; t += 20) {
    ambient::draw(Ambient::Balls, t, {0, 0, 0}, px, N);
    top |= px[0].r > 150;
    bottom |= px[N / 2].r > 150;
    for (uint16_t i = 1; i < N / 2; i++) CHECK(px[i] == px[N - i]);
  }
  CHECK(top && bottom);
}

TEST("Modus Effekte: Zug wird gemessen, Phase und Dauer wie sonst") {
  Sim s;
  s.setMode(Mode::Effect);
  const PullRecord r = s.pullFor(4000);
  CHECK_EQ(r.durationMs, 4000);
  CHECK(s.frame.phase == Phase::Idle);  // kein Fade-out
  CHECK(!s.frame.glow);
}

#include "sim.h"
#include "test.h"

TEST("Smart: Ruhe mit Bereitschaftsglimmen bzw. aus (D-30)") {
  Sim s;
  s.idle(100);
  CHECK(s.frame.phase == Phase::Idle);
  CHECK(s.frame.glow);
  ConfigPatch p;
  p.hasIdleGlow = true;
  p.idleGlow = false;
  CHECK(s.cfg.apply(p).ok());
  s.idle(10);
  CHECK(!s.frame.glow);
  CHECK(s.frame.pixel == (Rgb{0, 0, 0}));
}

TEST("Bereitschaftsglimmen: ganzer Ring, sehr langsam, ohne sichtbare Stufen") {
  Sim s;
  Rgb px[app::LED_COUNT];
  const auto sum = [&] {
    glowPixels(s.frame.glowQ8, px, app::LED_COUNT);
    int v = 0;
    for (const Rgb& p : px) v += p.g;
    return v;
  };
  s.idle(app::GLOW_FADE_IN_MS);
  int lo = 1 << 30, hi = 0, prev = sum();
  for (uint32_t t = 0; t < 2 * app::GLOW_PERIOD_MS; t += 20) {
    s.idle(20);
    const int v = sum();
    CHECK(v - prev <= 1 && prev - v <= 1);  // je Bild höchstens eine LED um eine Stufe
    uint8_t mn = 255, mx = 0;
    for (const Rgb& p : px) {
      CHECK(p.r == 0 && p.b == 0);
      mn = p.g < mn ? p.g : mn;
      mx = p.g > mx ? p.g : mx;
    }
    CHECK(mn >= 1 && mx - mn <= 1);  // alle LEDs an, praktisch gleich hell
    lo = v < lo ? v : lo;
    hi = v > hi ? v : hi;
    prev = v;
  }
  CHECK_NEAR(hi, 24 * 64 / 5, 8);  // Standardhelligkeit 64: Spitze 12,8
  CHECK_NEAR(lo, hi / 2, 8);
}

TEST("Bereitschaftsglimmen: nach dem Zug aus dem Dunkeln, folgt der Helligkeit, 0 = dunkel") {
  Sim s;
  s.pullFor(3000);
  s.idle(app::FADE_MS + 20);
  CHECK(s.frame.glow);
  CHECK(s.frame.glowQ8 < 64);
  s.idle(app::GLOW_FADE_IN_MS + app::GLOW_PERIOD_MS / 2);
  CHECK(s.frame.glowQ8 > 6 * 256);
  ConfigPatch p;
  p.hasBrightness = true;
  for (int b : {0, 1, 255}) {
    p.brightness = b;
    CHECK(s.cfg.apply(p).ok());
    uint16_t top = 0;
    for (uint32_t t = 0; t < app::GLOW_PERIOD_MS; t += 100) {
      s.idle(100);
      top = s.frame.glowQ8 > top ? s.frame.glowQ8 : top;
    }
    CHECK_NEAR(top, (b == 0 ? 0 : b == 1 ? app::GLOW_PEAK_MIN : app::GLOW_PEAK_MAX) * 256, 4);
  }
}

TEST("LED-02 Smart: Verlauf im Zug, danach Fade-out") {
  Sim s;
  s.eval(true);
  CHECK(s.frame.phase == Phase::Pull);
  CHECK(s.frame.color == (Rgb{0, 255, 0}));
  CHECK(s.frame.pixel == (Rgb{0, 64, 0}));
  for (uint32_t t = 10; t <= 3000; t += 10) s.eval(t % 500 == 0);  // letzter Impuls bei 3000
  CHECK(s.frame.color == (Rgb{255, 255, 0}));
  s.idle(990);
  CHECK(s.frame.phase == Phase::Pull);
  s.eval(false);  // t = 4000: Zugende
  CHECK(s.frame.phase == Phase::Fade);
  CHECK_EQ(s.frame.brightness, 64);
  s.idle(500);
  CHECK(s.frame.phase == Phase::Fade);
  CHECK_NEAR(s.frame.brightness, 64 * 127 / 255, 1);
  CHECK(s.frame.color == color::gradient(3990, 3000, 6000));  // letzte Zugfarbe
  s.idle(500);
  CHECK(s.frame.phase == Phase::Idle);
}

TEST("T-FW-11 Moduswechsel im Zug ändert die Dauer nicht") {
  Sim a, b;
  for (Sim* s : {&a, &b}) {
    for (uint32_t t = 0; t <= 4000; t += 10) {
      if (s == &b && t == 2000) s->setMode(Mode::Steady);
      if (s == &b && t == 2500) s->setMode(Mode::Off);
      if (s == &b && t == 3000) s->setMode(Mode::Smart);
      s->eval(t % 400 == 0);
      if (s == &b && t == 2200) {
        CHECK(s->frame.phase == Phase::Pull);
        CHECK(s->frame.color == (Rgb{255, 160, 60}));
      }
      if (s == &b && t == 2700) {
        CHECK(s->frame.phase == Phase::Pull);
        CHECK(s->frame.pixel == (Rgb{0, 0, 0}));
      }
      if (s == &b && t == 3500) CHECK(s->frame.color == color::gradient(3500, 3000, 6000));
    }
    while (s->done.empty()) s->eval(false);
  }
  CHECK_EQ(a.done[0].durationMs, b.done[0].durationMs);
}

TEST("T-FW-13 neuer Zug im Fade-out startet wieder bei Grün") {
  Sim s;
  s.pullFor(5000);
  CHECK(s.frame.phase == Phase::Fade);
  s.idle(390);
  s.eval(true);  // 400 ms nach Zugende
  CHECK(s.frame.phase == Phase::Pull);
  CHECK(s.frame.color == (Rgb{0, 255, 0}));
}

TEST("Wechsel weg von Smart bricht den Fade-out ab") {
  Sim s;
  s.pullFor(2000);
  CHECK(s.frame.phase == Phase::Fade);
  s.setMode(Mode::Steady);
  s.eval(false);
  CHECK(s.frame.phase == Phase::Idle);
  CHECK(s.frame.color == (Rgb{255, 160, 60}));
  s.setMode(Mode::Smart);
  s.eval(false);
  CHECK(s.frame.phase == Phase::Idle);  // Fade kommt nicht zurück
}

TEST("Off: LEDs aus, Züge werden weiter erfasst (LED-04)") {
  Sim s;
  s.setMode(Mode::Off);
  s.pullFor(2500);
  CHECK(s.frame.pixel == (Rgb{0, 0, 0}));
  CHECK(!s.frame.glow);
  CHECK_EQ(s.ses.pullCount(), 1);
}

TEST("Dauerlicht mit Stromgrenze") {
  Sim s;
  ConfigPatch p;
  p.hasMode = true; p.mode = Mode::Steady;
  p.hasSteadyColor = true; p.steadyR = 255; p.steadyG = 255; p.steadyB = 255;
  p.hasBrightness = true; p.brightness = 255;
  CHECK(s.cfg.apply(p).ok());
  s.eval(false);
  CHECK(s.frame.limited);
  CHECK_NEAR(s.frame.brightness, 88, 1);
  CHECK(s.frame.pixel == (Rgb{88, 88, 88}));
}

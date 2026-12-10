#include "app_config.h"
#include "led_effects.h"
#include "test.h"

namespace {

uint32_t sumCurrentMa(const Rgb* px, uint16_t n) {
  uint32_t s = 0;
  for (uint16_t i = 0; i < n; i++) s += ((uint32_t)px[i].r + px[i].g + px[i].b) * app::LED_MA_PER_CHANNEL / 255;
  return s;
}

}  // namespace

TEST("Effekte: Dauer, Ende und Stopp") {
  LedEffects fx;
  Rgb px[app::LED_COUNT] = {};
  CHECK(fx.current(0) == Effect::None);
  CHECK(!fx.render(0, 64, px, app::LED_COUNT));
  fx.start(Effect::Boot, 1000);
  CHECK(fx.current(1000) == Effect::Boot);
  CHECK(fx.current(1000 + app::BOOT_FX_MS - 1) == Effect::Boot);
  CHECK(fx.current(1000 + app::BOOT_FX_MS) == Effect::None);
  fx.start(Effect::Record, 5000);
  CHECK(fx.current(5000 + app::RECORD_FX_MS - 1) == Effect::Record);
  CHECK(!fx.render(5000 + app::RECORD_FX_MS, 64, px, app::LED_COUNT));
  fx.start(Effect::Record, 5000);
  fx.stop();
  CHECK(fx.current(5001) == Effect::None);
  CHECK(effectName(Effect::Record)[0] == 'r');
  CHECK(effectName(Effect::None)[0] == 'n');
}

TEST("Effekte: millis()-Überlauf") {
  LedEffects fx;
  fx.start(Effect::Record, 0xFFFFFFFFu - 100);
  CHECK(fx.current(500) == Effect::Record);
  CHECK(fx.current(app::RECORD_FX_MS) == Effect::None);
}

TEST("Boot-Komet: Kopf hell, Schweif kürzer als der Ring, Ende dunkel") {
  LedEffects fx;
  Rgb px[app::LED_COUNT];
  fx.start(Effect::Boot, 0);
  CHECK(fx.render(app::BOOT_FX_MS / 3, 255, px, app::LED_COUNT));
  int lit = 0;
  for (const Rgb& p : px) lit += p.g > 0;
  CHECK(lit >= 3 && lit <= 9);
  CHECK(fx.render(app::BOOT_FX_MS - 1, 255, px, app::LED_COUNT));
  for (const Rgb& p : px) CHECK(p.g <= 2);
}

TEST("Effekte halten die Stromgrenze und Helligkeit 0 ein") {
  LedEffects fx;
  Rgb px[app::LED_COUNT];
  for (Effect e : {Effect::Boot, Effect::Record}) {
    fx.start(e, 0);
    for (uint32_t t = 0; t < app::RECORD_FX_MS; t += 20) {
      if (!fx.render(t, 255, px, app::LED_COUNT)) break;
      CHECK(sumCurrentMa(px, app::LED_COUNT) <= app::LED_CURRENT_LIMIT_MA + 60);  // + Funken
    }
    fx.start(e, 0);
    CHECK(fx.render(500, 0, px, app::LED_COUNT));
    for (const Rgb& p : px) CHECK(p == (Rgb{0, 0, 0}));
  }
}

TEST("Farbkreis: Kanalsumme 255, Übergänge stetig") {
  for (int p = 0; p < 256; p++) {
    const Rgb c = color::wheel((uint8_t)p);
    CHECK_EQ(c.r + c.g + c.b, 255);
  }
  CHECK(color::wheel(0) == (Rgb{255, 0, 0}));
  CHECK(color::wheel(85) == (Rgb{0, 255, 0}));
  CHECK(color::wheel(170) == (Rgb{0, 0, 255}));
}

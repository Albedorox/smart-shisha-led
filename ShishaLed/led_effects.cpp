#include "led_effects.h"

#include "app_config.h"
#include "time_util.h"

namespace {

uint32_t durationOf(Effect e) {
  switch (e) {
    case Effect::Boot: return app::BOOT_FX_MS;
    case Effect::Record: return app::RECORD_FX_MS;
    case Effect::None: break;
  }
  return 0;
}

// Hüllkurve 0 … 255: weich ein- und ausblenden
uint8_t envelope(uint32_t t, uint32_t dur, uint32_t in, uint32_t out) {
  if (t < in) return (uint8_t)(255 * t / in);
  if (t + out > dur) return (uint8_t)(255 * (dur - t) / out);
  return 255;
}

// Kleiner Hash für reproduzierbares Funkeln (kein Zufall nötig)
uint32_t hash(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

}  // namespace

namespace color {

Rgb wheel(uint8_t pos) {
  if (pos < 85) return {(uint8_t)(255 - pos * 3), (uint8_t)(pos * 3), 0};
  if (pos < 170) {
    pos -= 85;
    return {0, (uint8_t)(255 - pos * 3), (uint8_t)(pos * 3)};
  }
  pos -= 170;
  return {(uint8_t)(pos * 3), 0, (uint8_t)(255 - pos * 3)};
}

}  // namespace color

void LedEffects::start(Effect e, uint32_t now) {
  effect_ = e;
  start_ = now;
}

Effect LedEffects::current(uint32_t now) const {
  if (effect_ == Effect::None) return Effect::None;
  return elapsed(now, start_) < durationOf(effect_) ? effect_ : Effect::None;
}

bool LedEffects::render(uint32_t now, uint8_t brightness, Rgb* px, uint16_t ledCount) const {
  const Effect e = current(now);
  if (e == Effect::None || ledCount == 0) return false;
  const uint32_t t = elapsed(now, start_);
  const uint32_t dur = durationOf(e);

  if (e == Effect::Boot) {
    // Komet: Kopf läuft 1,5 Runden, Schweif über 8 LEDs, quadratisch abklingend
    const Rgb head = {40, 255, 90};
    const uint8_t b = color::limitBrightness(head, brightness, ledCount, app::LED_MA_PER_CHANNEL,
                                             app::LED_CURRENT_LIMIT_MA).brightness;
    const uint8_t env = envelope(t, dur, 1, 400);
    const uint32_t pos256 = (uint32_t)ledCount * 256 * 3 / 2 * t / dur;  // Kopfposition × 256
    for (uint16_t i = 0; i < ledCount; i++) {
      const uint32_t at = (uint32_t)i * 256;
      const uint32_t back = (pos256 + (uint32_t)ledCount * 256 * 4 - at) % ((uint32_t)ledCount * 256);
      uint32_t k = 0;  // 0 … 255
      if (back < 8 * 256) {
        const uint32_t lin = 255 - back * 255 / (8 * 256);
        k = lin * lin / 255;
      }
      px[i] = color::scale(head, (uint8_t)(b * k / 255 * env / 255));
    }
    return true;
  }

  // Rekord: Regenbogen dreht sich (eine Runde je 1,2 s), dazu einzelne weiße Funken
  const uint8_t b = color::limitBrightness({255, 255, 0}, brightness, ledCount, app::LED_MA_PER_CHANNEL,
                                           app::LED_CURRENT_LIMIT_MA).brightness;
  const uint8_t env = envelope(t, dur, 150, 800);
  const uint8_t level = (uint8_t)(b * env / 255);
  const uint32_t spin = t * 256 / 1200;
  const uint32_t frame = t / 60;  // Funken wechseln alle 60 ms
  for (uint16_t i = 0; i < ledCount; i++) {
    const uint8_t pos = (uint8_t)((uint32_t)i * 256 / ledCount + spin);
    Rgb c = color::wheel(pos);
    if (hash(frame * 131u + i) % 11u == 0) c = {255, 255, 255};
    px[i] = color::scale(c, level);
  }
  return true;
}

const char* effectName(Effect e) {
  switch (e) {
    case Effect::Boot: return "boot";
    case Effect::Record: return "record";
    case Effect::None: break;
  }
  return "none";
}

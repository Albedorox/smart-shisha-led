#include "led_logic.h"

#include "app_config.h"
#include "time_util.h"

namespace {

LedFrame output(Phase phase, Rgb color, uint8_t brightness) {
  LedFrame f;
  f.phase = phase;
  f.color = color;
  const color::Limited l = color::limitBrightness(color, brightness, app::LED_COUNT,
                                                  app::LED_MA_PER_CHANNEL, app::LED_CURRENT_LIMIT_MA);
  f.brightness = l.brightness;
  f.limited = l.limited;
  f.pixel = color::scale(color, l.brightness);
  return f;
}

// Pegel des Bereitschaftsglimmens × 256, `t` ms nach Beginn der Ruhe
uint16_t glowLevel(uint32_t t, uint8_t brightness) {
  if (brightness == 0) return 0;
  uint32_t peak = (uint32_t)brightness * 256 / app::GLOW_PEAK_DIV;
  if (peak < app::GLOW_PEAK_MIN * 256u) peak = app::GLOW_PEAK_MIN * 256u;
  if (peak > app::GLOW_PEAK_MAX * 256u) peak = app::GLOW_PEAK_MAX * 256u;
  // Weiche Welle 0 … 1024 … 0 (3x² − 2x³), beginnt am dunkelsten Punkt
  const uint32_t half = app::GLOW_PERIOD_MS / 2, p = t % app::GLOW_PERIOD_MS;
  const uint32_t x = (p < half ? p : app::GLOW_PERIOD_MS - p) * 1024 / half;
  const uint32_t w = x * x / 1024 * (3 * 1024 - 2 * x) / 1024;
  uint32_t level = peak / 2 + peak / 2 * w / 1024;
  if (t < app::GLOW_FADE_IN_MS) level = level * t / app::GLOW_FADE_IN_MS;
  return (uint16_t)level;
}

}  // namespace

void glowPixels(uint16_t levelQ8, Rgb* px, uint16_t ledCount) {
  const uint8_t base = (uint8_t)(levelQ8 >> 8);
  // Reihenfolge i · 7: nacheinander umschaltende LEDs liegen über den Ring verteilt
  const uint32_t up = (uint32_t)(levelQ8 & 255) * ledCount / 256;
  for (uint16_t i = 0; i < ledCount; i++) {
    px[i] = {0, (uint8_t)(base + ((uint32_t)i * 7 % ledCount < up ? 1 : 0)), 0};
  }
}

LedFrame LedLogic::update(uint32_t now, const Config& cfg, const PullState& pull) {
  const bool smart = cfg.mode == Mode::Smart;

  const bool wasGlowing = glowing_;
  glowing_ = false;
  if (pull.active) {
    fading_ = false;  // neuer Zug hat Vorrang (LED-09)
    lastColor_ = color::gradient(elapsed(now, pull.startMs), cfg.yellowMs, cfg.redMs);
  } else if (wasActive_) {
    pullEnd_ = now;
    fading_ = smart;
  }
  wasActive_ = pull.active;
  if (!smart) fading_ = false;  // Wechsel weg von Smart bricht den Fade-out ab

  const Phase busy = pull.active ? Phase::Pull : Phase::Idle;
  switch (cfg.mode) {
    case Mode::Steady:
      return output(busy, cfg.steadyColor, cfg.brightness);
    case Mode::Effect:  // das Bild malt AmbientFx; Phase und Farbe wie beim Dauerlicht
      return output(busy, cfg.steadyColor, cfg.brightness);
    case Mode::Off:
      return output(busy, {0, 0, 0}, cfg.brightness);
    case Mode::Smart:
      break;
  }

  if (pull.active) return output(Phase::Pull, lastColor_, cfg.brightness);

  if (fading_) {
    const uint32_t since = elapsed(now, pullEnd_);
    if (since < app::FADE_MS) {
      LedFrame f = output(Phase::Fade, lastColor_, cfg.brightness);
      const uint8_t k = color::fadeFactor(since, app::FADE_MS);
      f.brightness = (uint8_t)(f.brightness * k / 255);
      f.pixel = color::scale(lastColor_, f.brightness);
      return f;
    }
    fading_ = false;
  }

  LedFrame f = output(Phase::Idle, {0, 0, 0}, cfg.brightness);
  if (cfg.idleGlow) {
    if (!wasGlowing) glowStart_ = now;
    glowing_ = true;
    f.glow = true;
    f.glowQ8 = glowLevel(elapsed(now, glowStart_), cfg.brightness);
    f.pixel = {0, (uint8_t)((f.glowQ8 + 255) >> 8), 0};  // hellste LED
  }
  return f;
}

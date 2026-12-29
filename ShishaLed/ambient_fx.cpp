#include "ambient_fx.h"

#include <string.h>

#include "app_config.h"
#include "led_effects.h"
#include "time_util.h"

namespace {

using color::hash;
using color::wheel;

const char* const NAMES[AMBIENT_COUNT] = {"rainbow", "fireworks", "balls",  "fire",    "ocean",
                                          "sparkle", "meteor",    "chase", "breathe", "colorloop"};

// Weiche Welle 0 … 254 … 0 über x = 0 … 255 (Ersatz für einen Sinus)
uint32_t wave(uint32_t x) {
  x &= 255;
  const uint32_t t = x < 128 ? x * 2 : (255 - x) * 2;
  return t * t * (765 - 2 * t) / 65025;
}

// Phase 0 … 255 einer Schwingung mit `period` ms
uint32_t phase(uint32_t t, uint32_t period) { return (t % period) * 256 / period; }

// Farbe c · k / 255 dazuaddieren, je Kanal höchstens 255
void add(Rgb& p, Rgb c, uint32_t k) {
  const uint32_t r = p.r + c.r * k / 255, g = p.g + c.g * k / 255, b = p.b + c.b * k / 255;
  p = {(uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(b > 255 ? 255 : b)};
}

// Abstand zweier Positionen auf einem Kreis mit Umfang `len`
uint32_t ringDist(uint32_t a, uint32_t b, uint32_t len) {
  const uint32_t d = a > b ? a - b : b - a;
  return d * 2 > len ? len - d : d;
}

// Zeitlich weiches Rauschen 0 … 255 je LED, neuer Zufallswert alle `step` ms
uint32_t noise(uint32_t seed, uint32_t i, uint32_t t, uint32_t step) {
  const uint32_t k = t / step, f = (t % step) * 255 / step;
  const uint32_t a = hash(seed + k * 64 + i) & 255, b = hash(seed + (k + 1) * 64 + i) & 255;
  return (a * (255 - f) + b * f) / 255;
}

void drawFireworks(uint32_t t, Rgb* px, uint32_t n) {
  constexpr uint32_t PERIOD = 2100, SLOTS = 3;  // drei Abschussrampen, zeitlich versetzt
  for (uint32_t s = 0; s < SLOTS; s++) {
    const uint32_t ts = t + s * PERIOD / SLOTS, p0 = ts % PERIOD;
    const uint32_t h = hash(ts / PERIOD * SLOTS + s + 7919);
    const uint32_t delay = (h >> 20) % 400;  // unregelmäßig zünden
    if (p0 < delay) continue;
    const uint32_t p = p0 - delay;
    if (p >= 1600) continue;
    const uint32_t center = (h % n) * 256;
    const Rgb c = (h >> 8) % 5 == 0 ? Rgb{255, 190, 90} : wheel((uint8_t)(h >> 12));
    // Kugel dehnt sich in 600 ms auf 5,5 LEDs aus und verblasst dann
    const uint32_t q = p < 600 ? 600 - p : 0;
    const uint32_t radius = 1408 - 1075 * (q * q / 600) / 600;
    const uint32_t lin = p < 200 ? 255 : 255 * (1600 - p) / 1400;
    const uint32_t fade = lin * lin / 255;
    for (uint32_t i = 0; i < n; i++) {
      const uint32_t d = ringDist(i * 256, center, n * 256);
      if (d > radius) continue;
      if (p < 120) {  // Zündblitz
        add(px[i], {255, 255, 255}, 255 - 255 * d / (radius + 1));
        continue;
      }
      const uint32_t k = fade * (128 + 127 * d / radius) / 255;
      if (p < 450) {
        add(px[i], c, k);
      } else if (hash(t / 45 * 64 + i + s * 4099) % 4 == 0) {
        add(px[i], {255, 255, 255}, lin * 3 / 4);  // Knistern
      } else {
        add(px[i], c, k * (p < 700 ? 255 - (p - 450) / 2 : 130) / 255);  // glüht dunkler nach
      }
    }
  }
}

void drawBalls(uint32_t t, Rgb* px, uint32_t n) {
  static const Rgb COLORS[3] = {{255, 30, 60}, {40, 255, 60}, {40, 90, 255}};
  static const uint32_t KEEP[3] = {84, 79, 74};  // Tempo nach dem Aufprall in Prozent
  const uint32_t floor = n / 2 * 256, top = n / 2 * 256;
  for (uint32_t b = 0; b < 3; b++) {
    uint32_t cycle = 0;
    for (uint32_t d = 1100; d >= 200; d = d * KEEP[b] / 100) cycle += d;
    uint32_t p = (t + b * 700) % cycle, d = 1100, h = top;
    while (p >= d) {
      p -= d;
      d = d * KEEP[b] / 100;
      h = h * KEEP[b] / 100 * KEEP[b] / 100;
    }
    const uint32_t y = 4 * (h * p / d) * (d - p) / d;  // Wurfparabel
    // Höhe 0 ist die LED unten; der Ball steigt auf beiden Seiten gleich hoch
    for (uint32_t i = 0; i < n; i++) {
      const uint32_t at = ringDist(i * 256, floor, n * 256);
      const uint32_t dist = at > y ? at - y : y - at;
      if (dist < 384) add(px[i], COLORS[b], 255 * (384 - dist) / 384);
    }
  }
}

void drawFire(uint32_t t, Rgb* px, uint32_t n) {
  for (uint32_t i = 0; i < n; i++) {
    const uint32_t slow = (noise(1000, (i + n - 1) % n, t, 260) + 2 * noise(1000, i, t, 260) +
                           noise(1000, (i + 1) % n, t, 260)) / 4;
    const uint32_t v = (slow * 5 + noise(500000, i, t, 110) * 3) / 8;
    const uint32_t heat = v <= 64 ? 0 : v >= 191 ? 255 : (v - 64) * 2;
    px[i] = {(uint8_t)(70 + heat * 185 / 255), (uint8_t)(heat * heat / 255 * 115 / 255),
             (uint8_t)(heat > 225 ? (heat - 225) / 2 : 0)};
  }
}

void drawOcean(uint32_t t, Rgb* px, uint32_t n) {
  for (uint32_t i = 0; i < n; i++) {
    const uint32_t x = i * 256 / n;
    const uint32_t a = wave(x * 2 + phase(t, 5900)), b = wave(x * 3 + 256 - phase(t, 4300));
    const uint32_t c = wave(x + phase(t, 9100));
    const uint32_t v = (a + b) / 2, sum = a + b + c;
    px[i] = {0, (uint8_t)(8 + v * 150 / 255), (uint8_t)(50 + (c * 115 + v * 90) / 255)};
    if (sum > 580) add(px[i], {255, 255, 255}, sum - 580);  // Schaumkrone
  }
}

void drawSparkle(uint32_t t, Rgb color, Rgb* px, uint32_t n) {
  for (uint32_t i = 0; i < n; i++) {
    px[i] = color::scale(color, 22);
    const uint32_t ti = t + hash(i + 77) % 1200, p = ti % 1200;
    if (p >= 700 || hash(ti / 1200 * 64 + i) % 5 >= 2) continue;
    const uint32_t lin = p < 150 ? 255 * p / 150 : 255 * (700 - p) / 550;
    const uint32_t k = lin * lin / 255;
    add(px[i], color, k);
    if (k > 170) add(px[i], {255, 255, 255}, (k - 170) * 2);
  }
}

void drawMeteor(uint32_t t, Rgb color, Rgb* px, uint32_t n) {
  const uint32_t len = n * 256, tail = len * 5 / 8;
  const uint32_t pos = (t % 1800) * len / 1800;
  for (uint32_t i = 0; i < n; i++) {
    const uint32_t back = (pos + len - i * 256) % len;
    uint32_t k = 0;
    if (len - back < 256) {
      k = 255 - (len - back) * 255 / 256;  // vorderste LED weich einblenden
    } else if (back < 256) {
      k = 255;
    } else if (back < tail) {
      const uint32_t lin = 255 - back * 255 / tail;
      k = lin * lin / 255 * (110 + hash(t / 90 * 64 + i) % 146) / 255;  // Schweif zerfällt ungleichmäßig
    }
    px[i] = color::scale(color, (uint8_t)k);
  }
}

}  // namespace

const char* ambientName(Ambient e) {
  const uint8_t i = (uint8_t)e;
  return NAMES[i < AMBIENT_COUNT ? i : 0];
}

bool ambientFromName(const char* name, Ambient* out) {
  for (uint8_t i = 0; i < AMBIENT_COUNT; i++) {
    if (!strcmp(name, NAMES[i])) {
      *out = (Ambient)i;
      return true;
    }
  }
  return false;
}

namespace ambient {

uint16_t speedFactor(uint8_t speed) {
  static const uint16_t AT[5] = {48, 128, 256, 512, 1024};  // bei Tempo 0, 25, 50, 75, 100
  if (speed >= 100) return AT[4];
  const uint8_t i = speed / 25;
  return (uint16_t)(AT[i] + (uint32_t)(AT[i + 1] - AT[i]) * (speed % 25) / 25);
}

void draw(Ambient e, uint32_t t, Rgb color, Rgb* px, uint16_t ledCount) {
  const uint32_t n = ledCount;
  for (uint32_t i = 0; i < n; i++) px[i] = {0, 0, 0};
  if (n < 2) return;
  switch (e) {
    case Ambient::Rainbow:
      for (uint32_t i = 0; i < n; i++) px[i] = wheel((uint8_t)(i * 256 / n + phase(t, 6000)));
      break;
    case Ambient::Fireworks: drawFireworks(t, px, n); break;
    case Ambient::Balls: drawBalls(t, px, n); break;
    case Ambient::Fire: drawFire(t, px, n); break;
    case Ambient::Ocean: drawOcean(t, px, n); break;
    case Ambient::Sparkle: drawSparkle(t, color, px, n); break;
    case Ambient::Meteor: drawMeteor(t, color, px, n); break;
    case Ambient::Chase: {
      const uint32_t pos = (t % 540) * 768 / 540;  // eine LED je 180 ms, weich überblendet
      for (uint32_t i = 0; i < n; i++) {
        const uint32_t d = ringDist(i * 256 % 768, pos, 768);
        if (d < 256) px[i] = color::scale(color, (uint8_t)(255 - d * 255 / 256));
      }
      break;
    }
    case Ambient::Breathe: {
      const uint32_t w = wave(phase(t, 4000));
      const Rgb c = color::scale(color, (uint8_t)(18 + w * w / 255 * 237 / 255));
      for (uint32_t i = 0; i < n; i++) px[i] = c;
      break;
    }
    case Ambient::ColorLoop: {
      const Rgb c = wheel((uint8_t)phase(t, 24000));
      for (uint32_t i = 0; i < n; i++) px[i] = c;
      break;
    }
  }
}

}  // namespace ambient

void AmbientFx::tick(uint32_t now, uint8_t speed) {
  uint32_t dt = elapsed(now, last_);
  last_ = now;
  if (dt > 100) dt = 100;  // Pause (anderer Modus, Spiel): einfach weiterlaufen
  frac_ += dt * ambient::speedFactor(speed);
  t_ += frac_ >> 8;
  frac_ &= 255;
}

color::Limited AmbientFx::render(Ambient e, Rgb color, uint8_t brightness, Rgb* px, uint16_t ledCount) const {
  ambient::draw(e, t_, color, px, ledCount);
  color::Limited l{brightness, false};
  if (e == Ambient::Breathe) {
    // Grenze der vollen Farbe für den ganzen Atemzug, sonst wäre die Welle oben abgeschnitten
    l = color::limitBrightness(color, brightness, ledCount, app::LED_MA_PER_CHANNEL, app::LED_CURRENT_LIMIT_MA);
  } else {
    uint32_t sum = 0;
    for (uint16_t i = 0; i < ledCount; i++) sum += (uint32_t)px[i].r + px[i].g + px[i].b;
    const uint32_t ma = sum * app::LED_MA_PER_CHANNEL / 255 * brightness / 255;
    if (ma > app::LED_CURRENT_LIMIT_MA) l = {(uint8_t)((uint32_t)brightness * app::LED_CURRENT_LIMIT_MA / ma), true};
  }
  for (uint16_t i = 0; i < ledCount; i++) px[i] = color::scale(px[i], l.brightness);
  return l;
}

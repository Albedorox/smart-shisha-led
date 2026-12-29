// Schreibt Bilder aller Dauereffekte als Text, für den Vergleich mit der Vorschau der Web-App (ambient_parity.js)
#include <cstdio>

#include "ambient_fx.h"
#include "app_config.h"

int main() {
  const Rgb colors[2] = {{255, 160, 60}, {0, 60, 255}};
  Rgb px[app::LED_COUNT];
  for (int s = 1; s <= 100; s++) std::printf("speed %d %u\n", s, ambient::speedFactor((uint8_t)s));
  for (uint8_t e = 0; e < AMBIENT_COUNT; e++) {
    for (int k = 0; k < 2; k++) {
      // Anfang dicht, dazu späte Zeiten (mehrere Stunden Laufzeit)
      for (uint32_t t = 0, i = 0; i < 1500; i++, t += i < 1200 ? 23 : 1234567) {
        ambient::draw((Ambient)e, t, colors[k], px, app::LED_COUNT);
        std::printf("%s %u %u,%u,%u ", ambientName((Ambient)e), t, colors[k].r, colors[k].g, colors[k].b);
        for (const Rgb& p : px) std::printf("%02x%02x%02x", p.r, p.g, p.b);
        std::printf("\n");
      }
    }
  }
}

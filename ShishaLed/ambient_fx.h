// Dauereffekte für den Modus „Effekte“ (ab FW 0.11.0), ohne LED-Treiber (host-testbar).
//
// Beliebte Effekte im Stil bekannter LED-Steuerungen, eigene Umsetzung für den 24er-Ring. Jedes Bild
// hängt nur von der Effektzeit ab (kein Zustand, kein Zufallsgenerator). Die Effektzeit läuft je nach
// Tempo langsamer oder schneller als die echte Zeit; beim Verstellen springt deshalb nichts.
// Die Web-App rechnet dieselben Formeln für ihre Vorschau (web/index.html, „Amb“): Änderungen hier
// dort nachziehen, test/host/ambient_parity.js vergleicht beide Seiten.
#pragma once

#include <stdint.h>

#include "color_math.h"

enum class Ambient : uint8_t {
  Rainbow,    // Regenbogen dreht sich
  Fireworks,  // Raketen platzen bunt und knistern aus
  Balls,      // drei Bälle springen vom unteren Punkt des Rings nach oben
  Fire,       // flackernde Glut
  Ocean,      // Wellen in Blau und Türkis
  Sparkle,    // Funkeln in der gewählten Farbe
  Meteor,     // Komet mit zerfallendem Schweif, gewählte Farbe
  Chase,      // Lauflicht, jede dritte LED, gewählte Farbe
  Breathe,    // Atmen, gewählte Farbe
  ColorLoop,  // ganzer Ring wechselt langsam die Farbe
};
constexpr uint8_t AMBIENT_COUNT = 10;

const char* ambientName(Ambient e);                    // Name in der API
bool ambientFromName(const char* name, Ambient* out);  // false: unbekannt

namespace ambient {

// Tempo 1 … 100 → Faktor × 256: 50 = normal, 100 = vierfach, 25 = halb
uint16_t speedFactor(uint8_t speed);

// Ein Bild mit vollen Farbwerten, vor Helligkeit und Stromgrenze
void draw(Ambient e, uint32_t t, Rgb color, Rgb* px, uint16_t ledCount);

}  // namespace ambient

class AmbientFx {
 public:
  // Effektzeit weiterdrehen; nach einer Pause geht es ohne Sprung weiter
  void tick(uint32_t now, uint8_t speed);
  uint32_t time() const { return t_; }

  // Bild mit Helligkeit und Stromgrenze (gerechnet mit den wirklich leuchtenden LEDs)
  color::Limited render(Ambient e, Rgb color, uint8_t brightness, Rgb* px, uint16_t ledCount) const;

 private:
  uint32_t t_    = 0;  // Effektzeit in ms
  uint32_t frac_ = 0;  // Rest × 256
  uint32_t last_ = 0;
};

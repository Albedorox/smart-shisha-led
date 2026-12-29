// Kurze Lichteffekte über der normalen LED-Logik, ohne LED-Treiber (host-testbar).
//
//   Boot:   grüner Komet, 1,5 Runden beim Einschalten („bin bereit“, zeigt auch, dass alle LEDs gehen)
//   Record: Regenbogen mit Funkeln, wenn ein Zug Platz 1 der Rangliste übernimmt (nur Smart)
//
// Ein Effekt läuft nur für seine feste Dauer. Ein neuer Zug und der Modus „Aus“ beenden ihn
// sofort (das entscheidet die Hauptschleife). Die Helligkeit folgt der Einstellung, mit derselben
// Stromgrenze wie die LED-Logik, gerechnet für die hellste Farbe des Effekts.
#pragma once

#include <stdint.h>

#include "color_math.h"

enum class Effect : uint8_t { None, Boot, Record };

class LedEffects {
 public:
  void start(Effect e, uint32_t now);
  void stop() { effect_ = Effect::None; }

  // Laufender Effekt; Effect::None, sobald die Dauer vorbei ist.
  Effect current(uint32_t now) const;

  // Füllt px[0 … ledCount−1]. false (px unverändert), wenn kein Effekt läuft.
  bool render(uint32_t now, uint8_t brightness, Rgb* px, uint16_t ledCount) const;

 private:
  Effect   effect_ = Effect::None;
  uint32_t start_  = 0;
};

const char* effectName(Effect e);

namespace color {
// Farbkreis 0 … 255: Rot → Grün → Blau → Rot, Kanalsumme immer 255
Rgb wheel(uint8_t pos);

// Kleiner Hash für reproduzierbares Funkeln (kein Zufall nötig)
uint32_t hash(uint32_t x);
}  // namespace color

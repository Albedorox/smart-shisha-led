// WLAN-Zugangspunkt, Weboberfläche und HTTP-API nach 06_api_contracts.md.
// Nur für den ESP32 (WebServer, ArduinoJson); die Logikmodule bleiben hardwarefrei.
#pragma once

#include <stdint.h>

#include "ambient_fx.h"
#include "config_manager.h"
#include "duel.h"
#include "feel.h"
#include "led_effects.h"
#include "led_logic.h"
#include "pull_detector.h"
#include "roulette.h"
#include "session_manager.h"
#include "time_util.h"
#include "vote.h"

struct WebContext {
  ConfigManager&  cfg;
  PullDetector&   det;
  SessionManager& ses;
  const LedFrame& frame;
  const LedEffects& fx;
  const Uptime&   up;
  Roulette&       rou;
  const bool&     rouOnRing;  // Roulette zeigt gerade auf dem Ring (led.effect = "roulette")
  Duel&           duel;
  const bool&     duelOnRing; // Wolken-Duell zeigt gerade auf dem Ring (led.effect = "duel")
  Vote&           vote;
  const bool&     voteOnRing; // Wer würde eher? zeigt gerade auf dem Ring (led.effect = "vote")
  Feel&           feel;
  const bool&     feelOnRing; // Bauchgefühl zeigt gerade auf dem Ring (led.effect = "feel")
  const AmbientFx& amb;
  const bool&     ambOnRing;  // Modus „Effekte“ zeigt gerade auf dem Ring (led.effect = "ambient")
};

void webBegin(WebContext* ctx);
void webLoop();

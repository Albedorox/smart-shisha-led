// Smart Shisha LED-Untersetzer – Einstieg (übernimmt die Rolle von main.cpp, D-19)
//
// Sensor, LED-Ring (Adafruit NeoPixel), offenes WLAN mit Web-App und HTTP-API
// (web_api.cpp, 06_api_contracts.md). Die Kernlogik (Blubber-Erkennung, Zugerkennung,
// Rangliste, LED-Logik) ist per Host-Tests geprüft; dieser Sketch verbindet sie
// nur mit der Hardware. Alle Daten sind flüchtig (SYS-03): nach dem Neustart
// gelten wieder die Standardwerte.
//
// Sensor: Beim Start wird an I²C (GPIO6/7) ein LIS2DW12 gesucht (accel_sensor.cpp).
// Ist er da, erkennt er das Blubbern. Sonst arbeitet die Firmware wie bisher mit dem
// SW-420 an GPIO0 (ISR-Latch).
//
// Shisha-Roulette (roulette.cpp, ab FW 0.7.0): Läuft ein Spiel, gehört der Ring dem Glücksrad.
// Ein Zugbeginn dreht es, solange es auf den nächsten Dreh wartet.
//
// Wolken-Duell (duel.cpp, ab FW 0.8.0): zwei Spieler ziehen abwechselnd eine Zielzeit. Läuft es,
// gehören Zugbeginn und Zugende dem Duell und der Ring zeigt Wolke und Zielzeit.
//
// Wer würde eher? (vote.cpp, ab FW 0.9.0): alle stimmen geheim am Handy ab. Der Ring zeigt, wer schon
// gestimmt hat, und löst auf. Haben alle gestimmt, startet ein Zugbeginn die Auflösung.
//
// Bauchgefühl (feel.cpp, ab FW 0.10.0): der Ring ist eine Skala zwischen zwei Gegensätzen. Ein Hellseher
// kennt das Ziel, die anderen schieben den Zeiger. Nach dem Einloggen löst ein Zugbeginn auf.
//
// Effekte (ambient_fx.cpp, ab FW 0.11.0): Modus mit zehn Dauereffekten, Helligkeit und Tempo einstellbar.
// Züge werden dabei weiter gemessen; ein laufendes Spiel hat am Ring Vorrang.
//
// Bibliotheken: Adafruit NeoPixel, ArduinoJson (Bibliotheksverwalter); WiFi und
// WebServer gehören zum ESP32-Arduino-Core.

#include <Adafruit_NeoPixel.h>
#include <string.h>

#include "accel_sensor.h"
#include "ambient_fx.h"
#include "app_config.h"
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
#include "web_api.h"

namespace {

Adafruit_NeoPixel ring(app::LED_COUNT, app::PIN_LED, NEO_GRB + NEO_KHZ800);

ConfigManager  cfg;
PullDetector   det;
SessionManager ses;
LedLogic       led;
LedFrame       frame;
LedEffects     fx;
Roulette       rou;
bool           rouOnRing = false;
Duel           duel;
bool           duelOnRing = false;
Vote           vote;
bool           voteOnRing = false;
Feel           feel;
bool           feelOnRing = false;
AmbientFx      amb;
bool           ambOnRing = false;
Uptime         up;
IntervalTimer  evalTimer(app::SENSOR_EVAL_MS);
IntervalTimer  frameTimer(app::LED_FRAME_MS);
WebContext     web{cfg, det, ses, frame, fx, up, rou, rouOnRing, duel, duelOnRing, vote, voteOnRing, feel, feelOnRing, amb, ambOnRing};

volatile bool     sensorLatch = false;
volatile uint32_t sensorEdges = 0;
LedFrame          shown;
bool              hasShown = false;
Rgb               fxPixels[app::LED_COUNT];
Rgb               shownPixels[app::LED_COUNT];
bool              hasShownPixels = false;

bool     useAccel = false;          // LIS2DW12 gefunden
uint32_t lastAboveWindows = 0;      // für die Diagnose „Impulse“
uint32_t appliedCfgVersion = 0xFFFFFFFF;

void IRAM_ATTR onSensorEdge() {
  sensorLatch = true;
  sensorEdges = sensorEdges + 1;
}

bool sensorLevelActive() {
  const bool high = digitalRead(app::PIN_SENSOR) == HIGH;
  return app::SENSOR_ACTIVE_LOW ? !high : high;
}

// Schreibt den Ring nur, wenn sich die Ausgabe geändert hat.
void showFrame(const LedFrame& f) {
  if (hasShown && f.pixel == shown.pixel) return;
  for (uint16_t i = 0; i < app::LED_COUNT; i++) ring.setPixelColor(i, f.pixel.r, f.pixel.g, f.pixel.b);
  ring.show();
  shown = f;
  hasShown = true;
  hasShownPixels = false;
}

// Effekt, Spiel oder Bereitschaftsglimmen: Bild schreiben, wenn es sich geändert hat; danach zeichnet showFrame() wieder
// vollständig.
void showPixels(const Rgb* px) {
  if (hasShownPixels && !memcmp(px, shownPixels, sizeof(shownPixels))) return;
  for (uint16_t i = 0; i < app::LED_COUNT; i++) ring.setPixelColor(i, px[i].r, px[i].g, px[i].b);
  ring.show();
  memcpy(shownPixels, px, sizeof(shownPixels));
  hasShownPixels = true;
  hasShown = false;
}

// SW-420: ISR-Latch und Pegel (Rückfallebene ohne LIS2DW12)
void evalSw420(uint32_t now, uint64_t u) {
  noInterrupts();
  const bool latched = sensorLatch;
  const uint32_t edges = sensorEdges;
  sensorLatch = false;
  sensorEdges = 0;
  interrupts();
  const bool level = sensorLevelActive();
  det.addEdges(edges, u);
  det.evaluate(now, u, latched || level, level, cfg.get().tailMs);
}

// LIS2DW12: Der Lesetask erkennt das Blubbern; hier nur Zustand übernehmen.
// Kein Pegel für die Dauer-aktiv-Erkennung: ein langer Zug ist beim Beschleunigungssensor normal.
void evalAccel(uint32_t now, uint64_t u) {
  if (cfg.version() != appliedCfgVersion) {
    appliedCfgVersion = cfg.version();
    accel::setThresholdPct(cfg.get().thresholdPct);
    accel::setAllAxes(cfg.get().allAxes);
  }
  const AccelSnapshot a = accel::snapshot();
  const uint32_t above = a.st.aboveWindows;
  det.addEdges(above >= lastAboveWindows ? above - lastAboveWindows : above, u);
  lastAboveWindows = above;
  const bool active = a.st.active && !a.lost;
  const int32_t since = (int32_t)(now - a.atMs);  // Task kann zwischen millis() und hier aktualisiert haben
  const uint32_t onsetAgo = active ? a.st.onsetAgoMs + (since > 0 ? (uint32_t)since : 0) : 0;
  det.evaluate(now, u, active, false, cfg.get().tailMs, app::MAX_PULL_MS, onsetAgo);
}

}  // namespace

void setup() {
  setCpuFrequencyMhz(app::CPU_FREQ_MHZ);
  Serial.begin(115200);
  const AccelProbe probe = accel::begin(cfg.get().thresholdPct, cfg.get().allAxes);
  useAccel = probe == AccelProbe::Found;
  if (useAccel) {
    Serial.printf("Sensor: LIS2DW12 an I2C 0x%02X (SDA GPIO%u, SCL GPIO%u)\n", accel::address(), app::PIN_SDA,
                  app::PIN_SCL);
  } else {
    if (probe == AccelProbe::WrongChip) {
      Serial.printf("I2C 0x%02X: WHO_AM_I 0x%02X ist kein LIS2DW12 (0x44)\n", accel::address(), accel::chipId());
    }
    Serial.printf("Sensor: SW-420 an GPIO%u\n", app::PIN_SENSOR);
    pinMode(app::PIN_SENSOR, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(app::PIN_SENSOR), onSensorEdge,
                    app::SENSOR_ACTIVE_LOW ? FALLING : RISING);
  }
  ring.begin();
  ring.clear();
  ring.show();

  const uint32_t now = millis();
  up.begin(now);
  evalTimer.begin(now);
  frameTimer.begin(now);
  webBegin(&web);
  rou.seed((uint32_t)random(0x7FFFFFFF) ^ micros());
  duel.seed((uint32_t)random(0x7FFFFFFF) ^ micros());  // Hardware-Zufall, mit laufendem Funk echt zufällig
  vote.seed((uint32_t)random(0x7FFFFFFF) ^ micros());
  feel.seed((uint32_t)random(0x7FFFFFFF) ^ micros());
  fx.start(Effect::Boot, millis());  // nach dem WLAN-Start, damit der Komet ganz zu sehen ist
  Serial.printf("ShishaLed %s – WLAN \"%s\", http://192.168.4.1\n", app::FW_VERSION, app::AP_SSID);
}

void loop() {
  const uint32_t now = millis();

  if (evalTimer.due(now)) {
    const uint64_t u = up.update(now);
    if (useAccel) evalAccel(now, u);
    else evalSw420(now, u);

    uint32_t seq;
    if (det.takeStartedPull(&seq)) {
      ses.onPullStarted(seq);
      if (duel.onPullStarted(now, seq, det.state().startMs)) {
        Serial.printf("Duell: Zug von Seite %c, Ziel %u ms\n", duel.side() ? 'B' : 'A', duel.targetMs());
      } else if (rou.onPullStarted(now)) {
        Serial.printf("Roulette: Zug dreht das Rad (Runde %lu)\n", (unsigned long)rou.lastSpin().seq);
      } else if (vote.onPullStarted(now)) {
        Serial.printf("Wer würde eher: Zug löst Frage %lu auf\n", (unsigned long)vote.round());
      } else if (feel.onPullStarted(now)) {
        Serial.printf("Bauchgefühl: Zug löst Runde %u auf (%u Punkte)\n", feel.turn(), feel.points());
      }
    }
    PullRecord rec;
    while (det.takeCompletedPull(&rec)) {
      ses.onPullCompleted(rec, cfg.get().diagnostic);
      const bool record = ses.lastPullWasRecord();
      // Duell: Dauer ohne Nachlaufzeit, beim LIS2DW12 um seine Verzögerung am Zugende bereinigt
      const uint32_t lag = useAccel ? app::DUEL_ACCEL_END_LAG_MS : 0;
      if (duel.onPullCompleted(now, rec.seq, rec.activeMs > lag ? rec.activeMs - lag : 0)) {
        const DuelTurn& t = duel.turn(duel.turnCount() - 1);
        Serial.printf("Duell: %u ms statt %u ms → %u Punkte\n", t.ms, t.targetMs, t.points);
      }
      Serial.printf("Zug %lu: %lu ms%s%s\n", (unsigned long)rec.seq, (unsigned long)rec.durationMs,
                    rec.truncated ? " (abgeschnitten)" : "", record ? " – neuer Rekord" : "");
      // Während eines Roulette-Spiels gehört der Ring dem Glücksrad; die Web-App feiert trotzdem.
      if (record && cfg.get().mode == Mode::Smart && !rou.ownsRing() && !duel.ownsRing() && !vote.ownsRing() &&
          !feel.ownsRing()) fx.start(Effect::Record, now);
    }
  }

  if (frameTimer.due(now)) {
    frame = led.update(now, cfg.get(), det.state());
    // Ein neuer Zug und „Aus“ haben Vorrang vor jedem Effekt.
    if (det.state().active || cfg.get().mode == Mode::Off) fx.stop();
    rou.tick(now);
    duel.tick(now);
    vote.tick(now);
    feel.tick(now);
    const uint8_t bri = cfg.get().brightness;
    // Vorrang: Effekt (Start-Komet) > Duell > Roulette > Wer würde eher (Spiele nicht im Modus „Aus“)
    // > Bauchgefühl > Dauereffekt > normale Anzeige. Es läuft ohnehin höchstens ein Spiel (die API lässt kein zweites zu).
    // Wartet das Rad auf den nächsten Dreh, zeigt ein Zug, der es nicht dreht, sein normales Licht.
    duelOnRing = false;
    voteOnRing = false;
    feelOnRing = false;
    ambOnRing = false;
    if (fx.render(now, bri, fxPixels, app::LED_COUNT)) {
      showPixels(fxPixels);
      rouOnRing = false;
    } else if (cfg.get().mode != Mode::Off && duel.render(now, bri, fxPixels)) {
      showPixels(fxPixels);
      rouOnRing = false;
      duelOnRing = true;
    } else if (cfg.get().mode != Mode::Off && rou.render(now, bri, frame.phase != Phase::Idle, fxPixels)) {
      showPixels(fxPixels);
      rouOnRing = true;
    } else if (cfg.get().mode != Mode::Off && vote.render(now, bri, frame.phase != Phase::Idle, fxPixels)) {
      showPixels(fxPixels);
      rouOnRing = false;
      voteOnRing = true;
    } else if (cfg.get().mode != Mode::Off && feel.render(now, bri, frame.phase != Phase::Idle, fxPixels)) {
      showPixels(fxPixels);
      rouOnRing = false;
      feelOnRing = true;
    } else if (cfg.get().mode == Mode::Effect) {
      amb.tick(now, cfg.get().effectSpeed);
      const color::Limited l = amb.render(cfg.get().effect, cfg.get().steadyColor, bri, fxPixels, app::LED_COUNT);
      frame.brightness = l.brightness;
      frame.limited = l.limited;
      showPixels(fxPixels);
      rouOnRing = false;
      ambOnRing = true;
    } else if (frame.glow) {
      glowPixels(frame.glowQ8, fxPixels, app::LED_COUNT);
      showPixels(fxPixels);
      rouOnRing = false;
    } else {
      showFrame(frame);
      rouOnRing = false;
    }
  }

  webLoop();
}

// Blubber-Erkennung aus Beschleunigungswerten (LIS2DW12, 400 Hz) ohne Hardwarezugriff.
//
// Verfahren wie im Testsketch B0_Beschleunigung (12_vibrationssensor_bewertung.md §5):
//   1. Bandpass 20 … 150 Hz je Achse (Schwerkraft und Wackeln fallen heraus).
//   2. Senkrechte Komponente (Projektion auf die gemessene Schwerkraft, damit egal ist,
//      wie herum das Modul klebt) oder alle Achsen zusammen.
//   3. Effektivwert je 100-ms-Fenster, Pegel = gleitend über 0,5 s.
//   4. Ruhepegel = Median der ruhigen Fenster der letzten 10 s (passt sich an den Tisch an).
//   5. Zugbeginn: 3 von 4 Fenstern über Schwelle (Schwelle = Faktor × Ruhepegel).
//      Einzelne Stöße (Klopfen, Glas abstellen) dauern kürzer und lösen nicht aus.
//   6. Zug läuft, solange der Pegel über 75 % der Schwelle liegt (Hysterese).
#pragma once

#include <stdint.h>

#include "app_config.h"

struct Biquad {
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  float step(float x) {
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
  void clear() { z1 = z2 = 0; }
  float gain2(float f, float fs) const;  // |H|² bei Frequenz f
};

// Butterworth 2. Ordnung (Audio-EQ-Cookbook, Q = 0,7071)
Biquad makeBiquad(float f0, float fs, bool highpass);

struct AccelStatus {
  bool     calibrating     = true;   // misst gerade die Ruhe (nach Start oder auf Wunsch)
  bool     active          = false;  // Blubbern erkannt (mit Haltezeit)
  bool     above           = false;  // letztes Fenster über der Schwelle
  float    levelMg         = 0;      // Pegel: Effektivwert im Band, gleitend über 0,5 s
  float    restMg          = 0;      // Ruhepegel
  float    thresholdMg     = 0;      // Schwelle = Ruhepegel × thresholdPct / 100
  float    peakMg          = 0;      // höchster Pegel der letzten 10 s
  float    noiseMg         = 0;      // Sensorrauschen im Band laut Datenblatt (Vergleich)
  bool     flat            = true;   // Z-Achse steht senkrecht (Modul liegt flach)
  uint32_t windows         = 0;      // Zähler der 100-ms-Fenster seit Start
  uint32_t aboveWindows    = 0;      // Zähler der Fenster über der Schwelle (Diagnose „Impulse“)
  uint32_t onsetAgoMs      = 0;      // nur mit active: Blubbern begann so lange vor dem Fensterende
  uint32_t rebases         = 0;      // Ruhepegel nach 60 s Daueraktivität neu gesetzt
};

class AccelDetector {
 public:
  // Startet mit Einschwingen und Ruhemessung.
  void begin(uint16_t thresholdPct, bool allAxes);
  // Ruhe neu messen (3 s nichts berühren).
  void recalibrate();
  void setThresholdPct(uint16_t pct);
  // Achsenwahl; ein Wechsel misst die Ruhe neu, weil der Pegel sich ändert.
  void setAllAxes(bool all);

  // Ein Messwert in mg. Rückgabe true, wenn damit ein 100-ms-Fenster fertig ist.
  bool addSample(float x, float y, float z);

  const AccelStatus& status() const { return st_; }
  uint16_t thresholdPct() const { return pct_; }
  bool allAxes() const { return all_; }

 private:
  static constexpr uint8_t PEAK_BUCKETS = 10;  // je 1 s

  void finishWindow();
  void startCalibration();
  void updateRest();
  void rebase();
  void updateThreshold();

  Biquad hpX_, hpY_, hpZ_, lpX_, lpY_, lpZ_;
  uint16_t pct_ = app::DEFAULT_THRESHOLD_PCT;
  bool     all_ = false;
  uint32_t samples_ = 0;      // seit begin(), zählt nur bis zum Ende des Einschwingens
  float    noise1_ = 0;       // Sensorrauschen im Band, eine Achse

  // laufendes Fenster
  uint16_t n_ = 0;
  float    sumV_ = 0, sumA_ = 0;          // Quadratsummen senkrecht / alle Achsen
  float    sumGx_ = 0, sumGy_ = 0, sumGz_ = 0;  // Rohwerte (Schwerkraft)

  // Schwerkraft und Einheitsvektor der Senkrechten
  float gx_ = 0, gy_ = 0, gz_ = 1000;
  float ux_ = 0, uy_ = 0, uz_ = 1;

  // letzte Fenster
  float   ms_[app::ACCEL_SMOOTH_WINDOWS] = {};   // mittlere Quadrate für den gleitenden Pegel
  float   recent_[app::ACCEL_REBASE_SPAN] = {};  // Fenster-Effektivwerte (auch aktive) für rebase()
  uint8_t msPos_ = 0, msCount_ = 0, recentPos_ = 0, recentCount_ = 0;
  uint8_t onsetBits_ = 0;      // Bit 0 = jüngstes Fenster über Schwelle (ohne Stöße)

  // Ruhepegel
  bool     calibrating_ = true;
  uint8_t  calibCount_ = 0;
  float    restBuf_[app::ACCEL_REST_WINDOWS] = {};
  uint8_t  restPos_ = 0, restCount_ = 0, restSinceUpdate_ = 0;
  uint8_t  guard_ = 0;         // Fenster nach Zugende, die nicht in den Ruhepegel gehen
  uint16_t activeWins_ = 0;

  float    peak_[PEAK_BUCKETS] = {};
  uint32_t peakSecond_[PEAK_BUCKETS] = {};

  AccelStatus st_;
};

// Median von n Werten (sortiert v dabei um)
float medianInPlace(float* v, uint16_t n);

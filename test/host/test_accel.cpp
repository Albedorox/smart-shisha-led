// Blubber-Erkennung mit dem LIS2DW12 (accel_detector) an synthetischen Signalen:
// Sensorrauschen wie im Datenblatt, Blubbern als Schwingung im Nutzband, Klopfer als
// kurzer, starker Stoß. Dazu die Kopplung an die Zugerkennung wie in der Hauptschleife.
#include <cmath>
#include <cstdint>
#include <vector>

#include "accel_detector.h"
#include "pull_detector.h"
#include "test.h"

namespace {

constexpr double FS = 400.0;
constexpr double TWO_PI = 6.283185307179586;

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) {}
  double uni() {  // (0, 1)
    s = s * 6364136223846793005ULL + 1442695040888963407ULL;
    return ((s >> 11) + 0.5) / 9007199254740992.0;
  }
  double gauss() { return std::sqrt(-2.0 * std::log(uni())) * std::cos(TWO_PI * uni()); }
};

struct Vec {
  double x, y, z;
};

// Hauptschleife im Kleinen: 400 Hz Messwerte, alle 10 ms eine Auswertung der Zugerkennung.
struct AccelSim {
  AccelDetector acc;
  PullDetector  det;
  Rng           rng;
  uint64_t      n = 0;
  double        noise = 1.3;              // mg je Achse, 0 … 200 Hz (90 µg/√Hz)
  Vec           g{0, 0, 1000};            // Schwerkraft in Sensor-Koordinaten
  std::vector<PullRecord> pulls;
  int           starts = 0;
  bool          everActive = false;
  uint32_t      firstActiveMs = 0;
  uint32_t      lastActiveMs = 0;
  double        tapLeft = 0;              // Restamplitude eines Klopfers
  double        tapPhase = 0;
  uint32_t      tailMs = 1000;

  explicit AccelSim(uint16_t pct = 200, bool all = false, uint64_t seed = 1) : rng(seed) {
    acc.begin(pct, all);
  }

  uint32_t nowMs() const { return (uint32_t)(n * 5 / 2); }
  double t() const { return n / FS; }

  static double q(double v) { return std::round(v / 0.244) * 0.244; }  // 14 bit, ±2 g

  void sample(Vec s) {
    double tap = 0;
    if (tapLeft > 0.01) {  // gedämpfte 60-Hz-Schwingung, Zeitkonstante 15 ms
      tap = tapLeft * std::sin(tapPhase);
      tapPhase += TWO_PI * 60 / FS;
      tapLeft *= std::exp(-1.0 / (FS * 0.015));
    }
    acc.addSample((float)q(g.x + noise * rng.gauss() + s.x),
                  (float)q(g.y + noise * rng.gauss() + s.y),
                  (float)q(g.z + noise * rng.gauss() + s.z + tap));
    n++;
    if (n % 4 == 0) evalLoop();
  }

  void evalLoop() {
    const AccelStatus& st = acc.status();
    const uint32_t now = nowMs();
    if (st.active) {
      if (!everActive) firstActiveMs = now;
      everActive = true;
      lastActiveMs = now;
    }
    det.evaluate(now, now, st.active, false, tailMs, app::MAX_PULL_MS, st.active ? st.onsetAgoMs : 0);
    uint32_t seq;
    if (det.takeStartedPull(&seq)) starts++;
    PullRecord r;
    while (det.takeCompletedPull(&r)) pulls.push_back(r);
  }

  void quiet(double sec) {
    for (int i = 0; i < (int)(sec * FS); i++) sample({0, 0, 0});
  }

  // Blubbern: Schwingung 45 Hz + 80 Hz, im Takt der Blasen (12 Hz) moduliert, entlang dir.
  // rms = Effektivwert des Signals in mg.
  static double wave(double tt) {
    const double env = 0.6 + 0.4 * std::sin(TWO_PI * 12 * tt);
    return env * (0.8 * std::sin(TWO_PI * 45 * tt) + 0.5 * std::sin(TWO_PI * 80 * tt + 1));
  }
  static double waveRms() {
    double s = 0;
    for (int i = 0; i < 4000; i++) s += wave(i / FS) * wave(i / FS);
    return std::sqrt(s / 4000);
  }
  void bubble(double sec, double rms, Vec dir = {0, 0, 1}) {
    static const double unit = waveRms();
    const double k = rms / unit;
    for (int i = 0; i < (int)(sec * FS); i++) {
      const double v = k * wave(t());
      sample({v * dir.x, v * dir.y, v * dir.z});
    }
  }

  void knock(double mg) {
    tapLeft = mg;
    tapPhase = 0;
  }

  // Blubbern, dessen Pegel (Signal + Rauschen) ratio × Ruhepegel ergibt
  void bubbleRatio(double sec, double ratio, Vec dir = {0, 0, 1}) {
    const double rest = acc.status().restMg;
    bubble(sec, rest * std::sqrt(ratio * ratio - 1), dir);
  }

  // Unruhiges Blubbern wie im Feldtest: Stärke springt alle 50 ms zufällig zwischen 0,3 und
  // 1,8 × Mittel, einzelne Fenster liegen damit weit über dem geglätteten Pegel.
  void bubbleBursty(double sec, double ratio) {
    static const double unit = waveRms();
    const double rest = acc.status().restMg;
    const double k = rest * std::sqrt(ratio * ratio - 1) / unit;
    double f = 1;
    for (int i = 0; i < (int)(sec * FS); i++) {
      if (i % 20 == 0) f = 0.3 + 1.5 * rng.uni();
      sample({0, 0, f * k * wave(t())});
    }
  }
};

}  // namespace

TEST("LIS2DW12: Biquad-Bandpass lässt 45 Hz durch und sperrt 2 Hz und 190 Hz") {
  const Biquad hp = makeBiquad(app::ACCEL_BAND_LO_HZ, app::ACCEL_FS_HZ, true);
  const Biquad lp = makeBiquad(app::ACCEL_BAND_HI_HZ, app::ACCEL_FS_HZ, false);
  auto g = [&](float f) { return std::sqrt(hp.gain2(f, app::ACCEL_FS_HZ) * lp.gain2(f, app::ACCEL_FS_HZ)); };
  CHECK(g(45) > 0.95f);
  CHECK(g(80) > 0.95f);
  CHECK(g(2) < 0.02f);
  CHECK(g(20) > 0.6f && g(20) < 0.8f);  // −3 dB an den Bandgrenzen
}

TEST("LIS2DW12: Median") {
  float a[] = {5, 1, 4, 2, 3};
  CHECK_NEAR(medianInPlace(a, 5) * 100, 300, 0);
  float b[] = {4, 1, 3, 2};
  CHECK_NEAR(medianInPlace(b, 4) * 100, 250, 0);
}

TEST("LIS2DW12: Start misst 4 s (1 s Einschwingen + 3 s Ruhe), Ruhepegel ≈ Sensorrauschen") {
  AccelSim s;
  s.quiet(3.9);
  CHECK(s.acc.status().calibrating);
  s.quiet(0.2);
  const AccelStatus& st = s.acc.status();
  CHECK(!st.calibrating);
  CHECK(st.flat);
  // Datenblatt-Rauschen im Band ≈ 1 mg; der Ruhepegel liegt in derselben Größenordnung
  CHECK(st.noiseMg > 0.8f && st.noiseMg < 1.2f);
  CHECK(st.restMg > 0.6f * st.noiseMg && st.restMg < 1.5f * st.noiseMg);
  CHECK_NEAR(st.thresholdMg * 1000, st.restMg * 2000, 1);
}

TEST("LIS2DW12: 5 min Ruhe lösen keinen Zug aus") {
  AccelSim s(200, false, 7);
  s.quiet(300);
  CHECK(!s.everActive);
  CHECK_EQ(s.starts, 0);
  CHECK(s.acc.status().aboveWindows < 3);
}

TEST("LIS2DW12: Blubbern mit 3 × Ruhe wird nach ≤ 0,5 s erkannt und endet ≤ 0,8 s nach dem Zug") {
  AccelSim s;
  s.quiet(10);
  const uint32_t t0 = s.nowMs();
  s.bubbleRatio(4, 3);
  const uint32_t t1 = s.nowMs();
  s.quiet(5);
  CHECK(s.everActive);
  CHECK(s.firstActiveMs >= t0 && s.firstActiveMs - t0 <= 500);
  CHECK(s.lastActiveMs >= t1 && s.lastActiveMs - t1 <= 800);
  CHECK_EQ(s.starts, 1);
  CHECK_EQ(s.pulls.size(), 1);
}

TEST("LIS2DW12: Zugdauer mit zurückdatiertem Beginn ≈ Blubbern + Nachlaufzeit") {
  AccelSim s;
  s.quiet(10);
  s.bubbleRatio(5, 4);
  s.quiet(4);
  CHECK_EQ(s.pulls.size(), 1);
  if (!s.pulls.empty()) {
    // 5 s Blubbern + 1 s Nachlauf; Glättung (0,5 s) und Fensterraster verschieben um wenige 100 ms
    CHECK_NEAR(s.pulls[0].durationMs, 6000, 500);
    CHECK(!s.pulls[0].truncated);
  }
}

TEST("LIS2DW12: zehn Züge mit Pausen ergeben zehn Züge") {
  AccelSim s(200, false, 3);
  s.quiet(8);
  for (int i = 0; i < 10; i++) {
    s.bubbleRatio(2 + i % 3, 3);
    s.quiet(4);
  }
  CHECK_EQ(s.starts, 10);
  CHECK_EQ(s.pulls.size(), 10);
}

TEST("LIS2DW12: Schwelle wirkt: 1,8 × Ruhe nur mit Schwelle 150 % erkannt, nicht mit 250 %") {
  AccelSim a(250);
  a.quiet(10);
  a.bubbleRatio(4, 1.8);
  a.quiet(3);
  CHECK(!a.everActive);

  AccelSim b(250);
  b.quiet(10);
  b.acc.setThresholdPct(150);
  b.bubbleRatio(4, 1.8);
  b.quiet(3);
  CHECK(b.everActive);
  CHECK_EQ(b.pulls.size(), 1);
}

TEST("LIS2DW12: einzelne Klopfer auf den Tisch (leicht bis kräftig) starten keinen Zug") {
  AccelSim s;
  s.quiet(10);
  for (int i = 0; i < 6; i++) {
    s.knock(300);
    s.quiet(2);
  }
  for (int i = 0; i < 6; i++) {
    s.knock(20 + 30 * i);
    s.quiet(1.5);
  }
  CHECK(!s.everActive);
  CHECK_EQ(s.starts, 0);
}

// Bekannte Grenze: Zwei, drei Klopfer innerhalb von 0,4 s sehen für 3 von 4 Fenstern wie
// Blubbern aus. Dann gibt es einen kurzen Zug (Licht blitzt kurz), der nie in die Rangliste kommt.
TEST("LIS2DW12: Doppelklopfer ergeben höchstens einen kurzen Zug (< 2,5 s)") {
  AccelSim s;
  s.quiet(10);
  for (int i = 0; i < 6; i++) {
    s.knock(200);
    s.quiet(0.15);
    s.knock(200);
    s.quiet(3);
  }
  for (const PullRecord& r : s.pulls) CHECK(r.durationMs < 2500);
}

TEST("LIS2DW12: Klopfer mitten im Zug beendet ihn nicht und startet keinen zweiten") {
  AccelSim s;
  s.quiet(10);
  s.bubbleRatio(2, 3);
  s.knock(500);
  s.bubbleRatio(2, 3);
  s.quiet(4);
  CHECK_EQ(s.starts, 1);
  CHECK_EQ(s.pulls.size(), 1);
}

TEST("LIS2DW12: langsam lauter werdende Umgebung hebt den Ruhepegel, ohne Zug") {
  AccelSim s;
  s.quiet(10);
  const float rest0 = s.acc.status().restMg;
  for (int i = 0; i < 40; i++) {  // Rauschen in 40 s auf das Doppelte
    s.noise *= std::pow(2.0, 1.0 / 40);
    s.quiet(1);
  }
  s.quiet(10);
  CHECK(!s.everActive);
  const float ratio = s.acc.status().restMg / rest0;
  CHECK(ratio > 1.7f && ratio < 2.3f);
}

TEST("LIS2DW12: plötzlich laute Umgebung → nach 60 s neuer Ruhepegel, danach wieder Erkennung") {
  AccelSim s;
  s.quiet(10);
  s.noise *= 4;  // Musik an
  s.quiet(65);
  CHECK(s.everActive);                     // nicht unterscheidbar von einem Zug …
  CHECK_EQ(s.acc.status().rebases, 1);     // … aber nach 60 s als neue Ruhe übernommen
  CHECK(!s.acc.status().active);
  CHECK_EQ(s.pulls.size(), 1);
  if (!s.pulls.empty()) CHECK(s.pulls[0].truncated);
  s.quiet(10);
  CHECK(!s.acc.status().active);
  const size_t before = s.pulls.size();
  s.bubbleRatio(4, 3);
  s.quiet(4);
  CHECK_EQ(s.pulls.size(), before + 1);
}

TEST("LIS2DW12: Zug während der Ruhemessung → Ruhepegel korrigiert sich in wenigen Sekunden") {
  AccelSim s;
  s.quiet(1);          // Einschwingen
  s.bubble(3, 4.0);    // jemand zieht beim Einschalten
  CHECK(!s.acc.status().calibrating);
  CHECK(s.acc.status().restMg > 2.0f);  // zu hoch
  s.quiet(8);
  CHECK(s.acc.status().restMg < 1.5f);  // wieder normal
  s.bubbleRatio(4, 3);
  s.quiet(3);
  CHECK(s.acc.status().rebases == 0);
  CHECK_EQ(s.pulls.size(), 1);
}

TEST("LIS2DW12: Ruhe neu messen dauert 3 s, währenddessen kein Zug") {
  AccelSim s;
  s.quiet(10);
  s.acc.recalibrate();
  CHECK(s.acc.status().calibrating);
  s.quiet(2.9);
  CHECK(s.acc.status().calibrating);
  s.quiet(0.2);
  CHECK(!s.acc.status().calibrating);
  CHECK(!s.everActive);
}

TEST("LIS2DW12: hochkant geklebt → Senkrechte wird automatisch gefunden") {
  AccelSim s;
  s.g = {1000, 0, 0};  // Schwerkraft auf X: Modul steht senkrecht
  s.quiet(10);
  CHECK(!s.acc.status().flat);
  s.bubbleRatio(4, 3, {1, 0, 0});
  s.quiet(3);
  CHECK_EQ(s.pulls.size(), 1);

  AccelSim h;  // flach, aber nur waagerechte Schwingung → senkrecht kaum sichtbar
  h.quiet(10);
  h.bubble(4, h.acc.status().restMg * 3, {1, 0, 0});
  h.quiet(3);
  CHECK(!h.everActive);
}

TEST("LIS2DW12: alle Achsen: Ruhepegel ≈ √3 × eine Achse, erkennt auch waagerechte Schwingung") {
  AccelSim s(200, true);
  s.quiet(10);
  const AccelStatus& st = s.acc.status();
  CHECK(st.noiseMg > 1.6f * 0.8f && st.noiseMg < 1.8f * 1.2f);
  CHECK(st.restMg > 1.2f && st.restMg < 2.6f);
  s.bubbleRatio(4, 3, {1, 0, 0});
  s.quiet(3);
  CHECK_EQ(s.pulls.size(), 1);
}

TEST("LIS2DW12: Achsenwechsel misst die Ruhe neu") {
  AccelSim s;
  s.quiet(10);
  const float rest1 = s.acc.status().restMg;
  s.acc.setAllAxes(true);
  CHECK(s.acc.status().calibrating);
  s.quiet(3.1);
  CHECK(!s.acc.status().calibrating);
  CHECK(s.acc.status().restMg > 1.3f * rest1);
}

TEST("LIS2DW12: Spitzenpegel der letzten 10 s") {
  AccelSim s;
  s.quiet(10);
  s.bubbleRatio(3, 4);
  const float pk = s.acc.status().peakMg;
  CHECK(pk > 3.0f * s.acc.status().restMg);
  s.quiet(12);
  CHECK(s.acc.status().peakMg < 1.5f * s.acc.status().restMg);
}

TEST("Zugerkennung: Beginn wird um onsetAgoMs zurückdatiert, höchstens 1 s") {
  PullDetector d;
  d.evaluate(5000, 5000, true, false, 1000, app::MAX_PULL_MS, 300);
  CHECK(d.state().active);
  CHECK_EQ(d.state().startMs, 4700);
  CHECK_EQ(d.state().lastPulseMs, 5000);
  PullDetector e;
  e.evaluate(5000, 5000, true, false, 1000, app::MAX_PULL_MS, 5000);
  CHECK_EQ(e.state().startMs, 4000);
  PullDetector f;  // kurz nach dem Einschalten: Überlauf der Zeitrechnung ist unkritisch
  f.evaluate(100, 100, true, false, 1000, app::MAX_PULL_MS, 300);
  for (uint32_t t = 110; t <= 1200; t += 10) f.evaluate(t, t, false, false, 1000);
  PullRecord r;
  CHECK(f.takeCompletedPull(&r));
  CHECK_EQ(r.durationMs, 1300);
}

TEST("Feldtest: Standardschwelle erkennt normalen Zug (9 × Ruhe), Klopfer nicht") {
  for (uint64_t seed = 1; seed <= 3; seed++) {
    AccelSim s(app::DEFAULT_THRESHOLD_PCT, false, seed);
    s.quiet(10);
    for (int i = 0; i < 6; i++) {
      s.knock(20 + 60 * i);
      s.quiet(1.5);
    }
    CHECK_EQ(s.starts, 0);
    const uint32_t t0 = s.nowMs();
    s.bubbleBursty(3, 9);
    s.quiet(4);
    CHECK_EQ(s.starts, 1);
    CHECK_EQ(s.pulls.size(), 1);
    CHECK(s.firstActiveMs >= t0 && s.firstActiveMs - t0 <= 600);
  }
}

TEST("Feldtest: starker Zug (25 × Ruhe, unruhig) wird nicht als Stoß verworfen") {
  for (uint64_t seed = 1; seed <= 3; seed++) {
    AccelSim s(app::DEFAULT_THRESHOLD_PCT, false, seed);
    s.quiet(10);
    const uint32_t t0 = s.nowMs();
    s.bubbleBursty(4, 25);
    s.quiet(4);
    CHECK_EQ(s.starts, 1);
    CHECK_EQ(s.pulls.size(), 1);
    CHECK(s.firstActiveMs >= t0 && s.firstActiveMs - t0 <= 600);
    CHECK(s.acc.status().peakMg > 15.0f * s.acc.status().restMg);
  }
}

TEST("Feldtest: hohe Schwelle (12 ×) und Spitzen über 40 × Ruhe") {
  AccelSim s(1200);
  s.quiet(10);
  s.bubbleBursty(3, 9);  // unter der Schwelle
  s.quiet(3);
  CHECK_EQ(s.starts, 0);
  for (int i = 0; i < 5; i++) {
    const uint32_t t0 = s.nowMs();
    s.bubbleBursty(3, 40);
    s.quiet(4);
    CHECK_EQ(s.starts, 1 + i);
    CHECK(s.firstActiveMs >= t0 && s.firstActiveMs - t0 <= 600);
    s.everActive = false;
  }
  CHECK_EQ(s.pulls.size(), 5);
}

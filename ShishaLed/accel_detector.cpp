#include "accel_detector.h"

#include <math.h>

using namespace app;

namespace {
constexpr float TWO_PI_F = 6.28318531f;
}

float Biquad::gain2(float f, float fs) const {
  const float w = TWO_PI_F * f / fs;
  const float c1 = cosf(w), s1 = sinf(w), c2 = cosf(2 * w), s2 = sinf(2 * w);
  const float nr = b0 + b1 * c1 + b2 * c2, ni = -(b1 * s1 + b2 * s2);
  const float dr = 1 + a1 * c1 + a2 * c2, di = -(a1 * s1 + a2 * s2);
  return (nr * nr + ni * ni) / (dr * dr + di * di);
}

Biquad makeBiquad(float f0, float fs, bool highpass) {
  const float w0 = TWO_PI_F * f0 / fs;
  const float c = cosf(w0), alpha = sinf(w0) / (2.0f * 0.70710678f);
  const float a0 = 1 + alpha;
  Biquad q;
  if (highpass) {
    q.b0 = (1 + c) / 2 / a0;
    q.b1 = -(1 + c) / a0;
    q.b2 = (1 + c) / 2 / a0;
  } else {
    q.b0 = (1 - c) / 2 / a0;
    q.b1 = (1 - c) / a0;
    q.b2 = (1 - c) / 2 / a0;
  }
  q.a1 = -2 * c / a0;
  q.a2 = (1 - alpha) / a0;
  return q;
}

float medianInPlace(float* v, uint16_t n) {
  if (!n) return 0;
  for (uint16_t i = 1; i < n; i++) {  // Einfügesortierung, n ≤ 100
    const float x = v[i];
    int j = (int)i - 1;
    while (j >= 0 && v[j] > x) {
      v[j + 1] = v[j];
      j--;
    }
    v[j + 1] = x;
  }
  return n % 2 ? v[n / 2] : 0.5f * (v[n / 2 - 1] + v[n / 2]);
}

namespace {

// Rauschen einer Achse im Nutzband: Rauschdichte × √(Rauschbandbreite der Filterkurve)
float bandNoiseMg() {
  const Biquad hp = makeBiquad(ACCEL_BAND_LO_HZ, ACCEL_FS_HZ, true);
  const Biquad lp = makeBiquad(ACCEL_BAND_HI_HZ, ACCEL_FS_HZ, false);
  const float df = 0.5f;
  float enbw = 0;
  for (float f = df / 2; f < ACCEL_FS_HZ / 2; f += df) {
    enbw += hp.gain2(f, ACCEL_FS_HZ) * lp.gain2(f, ACCEL_FS_HZ) * df;
  }
  return ACCEL_NOISE_UG_RTHZ / 1000.0f * sqrtf(enbw);
}

uint8_t bitCount(uint8_t v) {
  uint8_t c = 0;
  for (; v; v >>= 1) c += v & 1;
  return c;
}

}  // namespace

void AccelDetector::begin(uint16_t thresholdPct, bool allAxes) {
  hpX_ = hpY_ = hpZ_ = makeBiquad(ACCEL_BAND_LO_HZ, ACCEL_FS_HZ, true);
  lpX_ = lpY_ = lpZ_ = makeBiquad(ACCEL_BAND_HI_HZ, ACCEL_FS_HZ, false);
  pct_ = thresholdPct;
  all_ = allAxes;
  samples_ = 0;
  n_ = 0;
  sumV_ = sumA_ = sumGx_ = sumGy_ = sumGz_ = 0;
  gx_ = gy_ = 0;
  gz_ = 1000;
  ux_ = uy_ = 0;
  uz_ = 1;
  msPos_ = msCount_ = recentPos_ = recentCount_ = 0;
  for (float& p : peak_) p = 0;
  for (uint32_t& s : peakSecond_) s = 0;
  st_ = AccelStatus();
  noise1_ = bandNoiseMg();
  st_.noiseMg = noise1_ * (all_ ? sqrtf(3.0f) : 1.0f);
  startCalibration();
}

void AccelDetector::startCalibration() {
  calibrating_ = true;
  calibCount_ = 0;
  restPos_ = restCount_ = restSinceUpdate_ = 0;
  guard_ = 0;
  activeWins_ = 0;
  onsetBits_ = 0;
  st_.calibrating = true;
  st_.active = false;
  st_.above = false;
  st_.onsetAgoMs = 0;
}

void AccelDetector::recalibrate() { startCalibration(); }

void AccelDetector::setThresholdPct(uint16_t pct) {
  pct_ = pct;
  if (!calibrating_) updateThreshold();
}

void AccelDetector::setAllAxes(bool all) {
  if (all == all_) return;
  all_ = all;
  st_.noiseMg = noise1_ * (all_ ? sqrtf(3.0f) : 1.0f);
  msCount_ = 0;  // Pegel der anderen Metrik nicht mitschleppen
  recentCount_ = 0;
  startCalibration();
}

void AccelDetector::updateThreshold() { st_.thresholdMg = st_.restMg * pct_ / 100.0f; }

void AccelDetector::updateRest() {
  float tmp[ACCEL_REST_WINDOWS];
  for (uint8_t i = 0; i < restCount_; i++) tmp[i] = restBuf_[i];
  const float m = medianInPlace(tmp, restCount_);
  st_.restMg = m > ACCEL_REST_MIN_MG ? m : ACCEL_REST_MIN_MG;
  restSinceUpdate_ = 0;
  updateThreshold();
}

// 60 s ohne Pause über der Schwelle ist kein Zug mehr, sondern eine neue Umgebung
// (Musik, Kühlschrank, wackliger Tisch): die letzten 3 s werden der neue Ruhepegel.
void AccelDetector::rebase() {
  restPos_ = restCount_ = 0;
  for (uint8_t i = 0; i < recentCount_; i++) {
    restBuf_[restPos_++] = recent_[i];
    restCount_++;
  }
  restPos_ %= ACCEL_REST_WINDOWS;
  updateRest();
  st_.active = false;
  st_.onsetAgoMs = 0;
  onsetBits_ = 0;
  activeWins_ = 0;
  guard_ = 0;
  st_.rebases++;
}

bool AccelDetector::addSample(float x, float y, float z) {
  const float bx = lpX_.step(hpX_.step(x));
  const float by = lpY_.step(hpY_.step(y));
  const float bz = lpZ_.step(hpZ_.step(z));

  if (samples_ < ACCEL_SETTLE_SAMPLES) {
    // Filter schwingen ein; dabei die Lage (Schwerkraft) für die Senkrechte bestimmen
    sumGx_ += x;
    sumGy_ += y;
    sumGz_ += z;
    if (++samples_ == ACCEL_SETTLE_SAMPLES) {
      const float inv = 1.0f / ACCEL_SETTLE_SAMPLES;
      gx_ = sumGx_ * inv;
      gy_ = sumGy_ * inv;
      gz_ = sumGz_ * inv;
      sumGx_ = sumGy_ = sumGz_ = 0;
      const float g = sqrtf(gx_ * gx_ + gy_ * gy_ + gz_ * gz_);
      if (g >= ACCEL_GRAVITY_MIN_MG) {
        ux_ = gx_ / g;
        uy_ = gy_ / g;
        uz_ = gz_ / g;
      }
      st_.flat = fabsf(uz_) >= ACCEL_FLAT_MIN;
    }
    return false;
  }

  const float v = ux_ * bx + uy_ * by + uz_ * bz;
  sumV_ += v * v;
  sumA_ += bx * bx + by * by + bz * bz;
  sumGx_ += x;
  sumGy_ += y;
  sumGz_ += z;
  if (++n_ < ACCEL_WIN_SAMPLES) return false;
  finishWindow();
  return true;
}

void AccelDetector::finishWindow() {
  const float inv = 1.0f / n_;
  const float ms = (all_ ? sumA_ : sumV_) * inv;
  const float wgx = sumGx_ * inv, wgy = sumGy_ * inv, wgz = sumGz_ * inv;
  n_ = 0;
  sumV_ = sumA_ = sumGx_ = sumGy_ = sumGz_ = 0;

  const float w = sqrtf(ms);  // Effektivwert dieses Fensters
  ms_[msPos_] = ms;
  msPos_ = (msPos_ + 1) % ACCEL_SMOOTH_WINDOWS;
  if (msCount_ < ACCEL_SMOOTH_WINDOWS) msCount_++;
  float acc = 0;
  for (uint8_t i = 0; i < msCount_; i++) acc += ms_[i];
  const float level = sqrtf(acc / msCount_);
  recent_[recentPos_] = w;
  recentPos_ = (recentPos_ + 1) % ACCEL_REBASE_SPAN;
  if (recentCount_ < ACCEL_REBASE_SPAN) recentCount_++;

  st_.windows++;
  st_.levelMg = level;

  auto trackGravity = [&](float k) {
    gx_ += (wgx - gx_) * k;
    gy_ += (wgy - gy_) * k;
    gz_ += (wgz - gz_) * k;
    const float g = sqrtf(gx_ * gx_ + gy_ * gy_ + gz_ * gz_);
    if (g >= ACCEL_GRAVITY_MIN_MG) {
      ux_ = gx_ / g;
      uy_ = gy_ / g;
      uz_ = gz_ / g;
    }
    st_.flat = fabsf(uz_) >= ACCEL_FLAT_MIN;
  };
  auto pushRest = [&]() {
    restBuf_[restPos_] = w;
    restPos_ = (restPos_ + 1) % ACCEL_REST_WINDOWS;
    if (restCount_ < ACCEL_REST_WINDOWS) restCount_++;
  };

  if (calibrating_) {
    pushRest();
    trackGravity(0.2f);
    if (++calibCount_ >= ACCEL_CALIB_WINDOWS) {
      calibrating_ = false;
      st_.calibrating = false;
      updateRest();
    }
    return;
  }

  // höchster Pegel der letzten 10 s, in Sekundenfächern
  const uint32_t sec = st_.windows / 10;
  const uint8_t b = sec % PEAK_BUCKETS;
  if (peakSecond_[b] != sec) {
    peakSecond_[b] = sec;
    peak_[b] = 0;
  }
  if (level > peak_[b]) peak_[b] = level;
  float pk = 0;
  for (uint8_t i = 0; i < PEAK_BUCKETS; i++) {
    if (peakSecond_[i] + PEAK_BUCKETS > sec && peak_[i] > pk) pk = peak_[i];
  }
  st_.peakMg = pk;

  const float thr = st_.thresholdMg;
  const bool over = w > thr;
  const bool shock = w > st_.restMg * ACCEL_SHOCK_RATIO && w > thr * ACCEL_SHOCK_OVER_THR;
  st_.above = over;
  if (over) st_.aboveWindows++;
  onsetBits_ = (uint8_t)(((onsetBits_ << 1) | (over && !shock ? 1 : 0)) & ((1u << ACCEL_ONSET_SPAN) - 1));

  if (!st_.active) {
    if (bitCount(onsetBits_) >= ACCEL_ONSET_NEED) {
      // Beginn = Anfang des ältesten Fensters über der Schwelle in der Spanne
      uint8_t oldest = 0;
      for (uint8_t i = 0; i < ACCEL_ONSET_SPAN; i++) {
        if (onsetBits_ & (1u << i)) oldest = i;
      }
      st_.active = true;
      st_.onsetAgoMs = (oldest + 1) * ACCEL_WIN_MS;
      activeWins_ = 0;
      onsetBits_ = 0;
    }
  } else {
    activeWins_++;
    st_.onsetAgoMs += ACCEL_WIN_MS;
    if (level < thr * ACCEL_HOLD_RATIO) {
      st_.active = false;
      st_.onsetAgoMs = 0;
      guard_ = ACCEL_GUARD_WINDOWS;
      onsetBits_ = 0;
    } else if (activeWins_ >= ACCEL_REBASE_WINDOWS) {
      rebase();
      return;
    }
  }

  // Ruhepegel und Lage nur aus ruhigen Fenstern
  if (!st_.active && !over) {
    if (guard_) {
      guard_--;
    } else {
      pushRest();
      trackGravity(0.02f);
      if (++restSinceUpdate_ >= ACCEL_REST_UPDATE) updateRest();
    }
  }
}

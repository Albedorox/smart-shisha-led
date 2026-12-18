#include "duel.h"

#include <math.h>
#include <string.h>

#include "roulette.h"  // rouColor: dieselbe Palette wie das Roulette
#include "time_util.h"
#include "utf8_util.h"

namespace {

constexpr int N = (int)app::LED_COUNT;
static_assert(app::LED_COUNT == 24, "Ringaufteilung des Duells ist für 24 LEDs ausgelegt");

constexpr int HOME_A = 18;          // links (9 Uhr), LED 0 = oben
constexpr int HOME_B = 6;           // rechts (3 Uhr)
constexpr int LOW_FIRST = 7;        // unterer Bogen LED 7 … 17
constexpr int LOW_COUNT = 11;
constexpr uint8_t DEFAULT_COLOR[2] = {0, 5};  // Rot gegen Blau
constexpr uint32_t MOVE_DELAY_MS = 1200;      // Ergebnis: erst die Zeit zeigen, dann wandert die Wolke
constexpr uint32_t MOVE_MS = 900;
constexpr uint32_t BREATH_MS = 2400;

bool sameName(const char* a, const char* b) {
  for (; *a && *b; a++, b++) {
    char x = *a, y = *b;
    if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
    if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
    if (x != y) return false;
  }
  return *a == *b;
}

void copyStr(char* dst, const char* src, size_t size) {
  strncpy(dst, src, size - 1);
  dst[size - 1] = '\0';
}

float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// LED des unteren Bogens: Schritt j (0 = an der Seite des Spielers) für Seite side
int lowLed(uint8_t side, int j) { return side == 0 ? LOW_FIRST + LOW_COUNT - 1 - j : LOW_FIRST + j; }

float breath(uint32_t t) { return 0.5f + 0.5f * cosf(6.2831853f * (float)(t % BREATH_MS) / BREATH_MS); }

}  // namespace

Duel::Duel() = default;

void Duel::seed(uint32_t s) {
  rng_ = s ^ 0x2545F491u;
  if (!rng_) rng_ = 1;
}

uint32_t Duel::next() {
  uint32_t x = rng_;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rng_ = x;
  return x;
}

uint8_t Duel::pointsFor(uint32_t errMs) {
  if (errMs <= app::DUEL_HIT3_MS) return 3;
  if (errMs <= app::DUEL_HIT2_MS) return 2;
  if (errMs <= app::DUEL_HIT1_MS) return 1;
  return 0;
}

void Duel::touch(uint32_t now) {
  lastAction_ = now;
  if (asleep_) {
    asleep_ = false;
    version_++;
  }
}

void Duel::setState(uint32_t now, DuelState s) {
  state_ = s;
  stateMs_ = now;
  version_++;
}

void Duel::newRound() {
  round_++;
  turnInRound_ = 0;
  side_ = (uint8_t)((firstStarter_ + round_ - 1) % 2);
  targetMs_ = (uint16_t)(app::DUEL_TARGET_MIN_MS + (next() % app::DUEL_TARGET_STEPS) * app::DUEL_TARGET_STEP_MS);
}

void Duel::begin(uint32_t now, uint8_t starter) {
  for (DuelPlayer& p : players_) {
    p.points = 0;
    p.hits = 0;
  }
  firstStarter_ = starter;
  round_ = 0;
  pos_ = prevPos_ = 0;
  turnCount_ = 0;
  for (DuelTurn& t : turns_) t = DuelTurn();
  asleep_ = false;
  newRound();
  touch(now);
  setState(now, DuelState::Ready);
}

DuelErr Duel::start(uint32_t now, const char* a, size_t aLen, const char* b, size_t bLen, int32_t colorA,
                    int32_t colorB, int32_t rounds) {
  if (rounds < app::DUEL_MIN_ROUNDS || rounds > app::DUEL_MAX_ROUNDS) return DuelErr::OutOfRange;
  if (colorA < -1 || colorA >= (int32_t)app::ROU_MAX_PLAYERS || colorB < -1 || colorB >= (int32_t)app::ROU_MAX_PLAYERS) {
    return DuelErr::OutOfRange;
  }
  char na[app::NAME_BUF], nb[app::NAME_BUF];
  if (utf8::normalizeName(a, aLen, app::NAME_MAX_CODEPOINTS, "", na, sizeof(na)) != utf8::NameResult::Ok ||
      utf8::normalizeName(b, bLen, app::NAME_MAX_CODEPOINTS, "", nb, sizeof(nb)) != utf8::NameResult::Ok) {
    return DuelErr::InvalidName;
  }
  if (sameName(na, nb)) return DuelErr::NameTaken;
  uint8_t ca = colorA >= 0 ? (uint8_t)colorA : DEFAULT_COLOR[0];
  uint8_t cb = colorB >= 0 ? (uint8_t)colorB : DEFAULT_COLOR[1];
  if (ca == cb) {
    if (colorA >= 0 && colorB >= 0) return DuelErr::ColorTaken;
    // nur eine gewählt und sie trifft den Standard der anderen Seite: die andere ausweichen lassen
    if (colorA < 0) ca = cb == DEFAULT_COLOR[0] ? DEFAULT_COLOR[1] : DEFAULT_COLOR[0];
    else cb = ca == DEFAULT_COLOR[1] ? DEFAULT_COLOR[0] : DEFAULT_COLOR[1];
  }
  copyStr(players_[0].name, na, sizeof(players_[0].name));
  copyStr(players_[1].name, nb, sizeof(players_[1].name));
  players_[0].color = ca;
  players_[1].color = cb;
  rounds_ = (uint8_t)rounds;
  next();
  next();
  rng_ ^= now * 2654435761u;
  if (!rng_) rng_ = 1;
  begin(now, 0);
  return DuelErr::None;
}

DuelErr Duel::rematch(uint32_t now) {
  if (state_ == DuelState::Off) return DuelErr::NotOff;
  if (state_ != DuelState::Over) return DuelErr::NotOver;
  begin(now, (uint8_t)(firstStarter_ ^ 1));
  return DuelErr::None;
}

DuelErr Duel::redo(uint32_t now, uint32_t turn) {
  if (state_ != DuelState::Scored || turnCount_ == 0 || turn != turnCount_) return DuelErr::Stale;
  const DuelTurn& t = turns_[turnCount_ - 1];
  DuelPlayer& p = players_[t.side];
  p.points = (int16_t)(p.points - t.points);
  if (t.points == 3 && p.hits) p.hits--;
  pos_ = prevPos_;
  turnCount_--;
  turns_[turnCount_] = DuelTurn();
  touch(now);
  setState(now, DuelState::Ready);
  return DuelErr::None;
}

void Duel::end() {
  state_ = DuelState::Off;
  asleep_ = false;
  round_ = 0;
  turnCount_ = 0;
  pos_ = prevPos_ = 0;
  version_++;
}

void Duel::wake(uint32_t now) { touch(now); }

int8_t Duel::winner() const {
  if (state_ != DuelState::Over || pos_ == 0) return -1;
  return pos_ > 0 ? 0 : 1;
}

uint32_t Duel::stateElapsed(uint32_t now) const { return elapsed(now, stateMs_); }

uint32_t Duel::pullElapsed(uint32_t now) const {
  return state_ == DuelState::Pulling ? elapsed(now, pullStartMs_) : 0;
}

uint32_t Duel::sleepInMs(uint32_t now) const {
  if (state_ == DuelState::Off || asleep_) return 0;
  const uint32_t t = elapsed(now, lastAction_);
  return t < app::DUEL_SLEEP_MS ? app::DUEL_SLEEP_MS - t : 0;
}

bool Duel::onPullStarted(uint32_t now, uint32_t seq, uint32_t startMs) {
  if (state_ != DuelState::Ready || asleep_) return false;
  pullSeq_ = seq;
  // Zurückdatiert höchstens bis zum Beginn von „bereit“: Was davor lag, gehört nicht zum Zug.
  pullStartMs_ = (int32_t)(startMs - stateMs_) < 0 ? stateMs_ : startMs;
  touch(now);
  setState(now, DuelState::Pulling);
  return true;
}

bool Duel::onPullCompleted(uint32_t now, uint32_t seq, uint32_t ms) {
  if (state_ != DuelState::Pulling || seq != pullSeq_) return false;
  const uint32_t err = ms > targetMs_ ? ms - targetMs_ : targetMs_ - ms;
  const uint8_t pts = pointsFor(err);
  DuelTurn& t = turns_[turnCount_ < app::DUEL_MAX_TURNS ? turnCount_ : app::DUEL_MAX_TURNS - 1];
  t.side = side_;
  t.round = round_;
  t.targetMs = targetMs_;
  t.ms = (uint16_t)(ms > 65000 ? 65000 : ms);
  t.points = pts;
  if (turnCount_ < app::DUEL_MAX_TURNS) turnCount_++;
  DuelPlayer& p = players_[side_];
  p.points = (int16_t)(p.points + pts);
  if (pts == 3 && p.hits < 255) p.hits++;
  prevPos_ = pos_;
  pos_ = (int8_t)(pos_ + (side_ == 0 ? (int)pts : -(int)pts));
  touch(now);
  setState(now, DuelState::Scored);
  return true;
}

// Nach dem Ergebnis: nächster Zug, nächste Runde oder Ende
void Duel::advance(uint32_t now) {
  if (turnInRound_ == 0) {
    turnInRound_ = 1;
    side_ ^= 1;
    setState(now, DuelState::Ready);
    return;
  }
  const int ap = pos_ < 0 ? -pos_ : pos_;
  const bool knockout = ap >= app::DUEL_WIN_STEPS;
  const bool last = round_ >= rounds_;
  const bool extraLeft = round_ < rounds_ + app::DUEL_EXTRA_ROUNDS;
  if (knockout || (last && (pos_ != 0 || !extraLeft))) {
    setState(now, DuelState::Over);
    return;
  }
  newRound();
  setState(now, DuelState::Ready);
}

void Duel::tick(uint32_t now) {
  if (state_ == DuelState::Scored && elapsed(now, stateMs_) >= app::DUEL_SCORE_MS) advance(now);
  if (state_ == DuelState::Pulling && elapsed(now, stateMs_) >= app::DUEL_PULL_TIMEOUT_MS) {
    setState(now, DuelState::Ready);
  }
  if (state_ != DuelState::Off && !asleep_ && elapsed(now, lastAction_) >= app::DUEL_SLEEP_MS) {
    asleep_ = true;
    version_++;
  }
}

// ---- Ring ----

bool Duel::render(uint32_t now, uint8_t brightness, Rgb* px) const {
  if (state_ == DuelState::Off || asleep_) return false;

  float lvl[N], white[N];
  Rgb col[N];
  const Rgb ca = rouColor(players_[0].color), cb = rouColor(players_[1].color);
  for (int i = 0; i < N; i++) {
    lvl[i] = 0;
    white[i] = 0;
    col[i] = {0, 0, 0};
  }
  const uint32_t t = elapsed(now, stateMs_);

  if (state_ == DuelState::Over) {
    const int8_t w = winner();
    const float k = breath(t);
    for (int i = 0; i < N; i++) {
      if (w < 0) col[i] = (i >= 12) ? ca : cb;  // unentschieden: halb/halb
      else col[i] = w == 0 ? ca : cb;
      lvl[i] = 0.3f + 0.55f * k;
    }
    const int home = w == 0 ? HOME_A : w == 1 ? HOME_B : 0;
    white[home] = 0.6f;
    lvl[home] = 1.0f;
  } else {
    // Wolke: Position in LEDs ab der Mitte, im Uhrzeigersinn positiv (Richtung B)
    float cloud = -(float)pos_;
    if (state_ == DuelState::Scored && t < MOVE_DELAY_MS + MOVE_MS) {
      const float x = t <= MOVE_DELAY_MS ? 0.0f : (float)(t - MOVE_DELAY_MS) / MOVE_MS;
      const float e = 1.0f - (1.0f - x) * (1.0f - x);
      cloud = -((float)prevPos_ + ((float)pos_ - (float)prevPos_) * e);
    }
    const float lim = (float)app::DUEL_WIN_STEPS;
    if (cloud > lim) cloud = lim;
    if (cloud < -lim) cloud = -lim;
    for (int k = -app::DUEL_WIN_STEPS; k <= app::DUEL_WIN_STEPS; k++) {
      const int i = (k + N) % N;
      const float d = fabsf((float)k - cloud);
      col[i] = (float)k < cloud ? ca : cb;
      lvl[i] = 0.22f;
      if (d < 1.6f) {
        const float c = 1.0f - d / 1.6f;
        white[i] = 0.75f * c;
        lvl[i] = 0.22f + 0.4f * c;
      }
    }
    // Heimat-LEDs etwas heller
    lvl[HOME_A] = 0.5f;
    lvl[HOME_B] = 0.5f;
    col[HOME_A] = ca;
    col[HOME_B] = cb;

    // Unterer Bogen: Zielzeit des Spielers, der dran ist
    const Rgb cs = side_ == 0 ? ca : cb;
    const int n = targetMs_ / 500;
    if (state_ == DuelState::Ready) {
      const float k = breath(t);
      for (int j = 0; j < n && j < LOW_COUNT; j++) {
        const int i = lowLed(side_, j);
        col[i] = cs;
        lvl[i] = 0.25f + 0.6f * k;
      }
    } else if (state_ == DuelState::Pulling) {
      const uint32_t pe = elapsed(now, pullStartMs_);
      const uint32_t shown = (pe < app::DUEL_SHOW_MS ? pe : app::DUEL_SHOW_MS) / 500;
      for (int j = 0; j < n && j < LOW_COUNT; j++) {
        const int i = lowLed(side_, j);
        col[i] = cs;
        if ((uint32_t)j < shown) {
          lvl[i] = 1.0f;
          white[i] = 0.35f;
        } else {
          lvl[i] = 0.12f;  // Blindflug
        }
      }
    } else {  // Scored: gezogene Zeit gegen Ziel, Überzug rot
      const DuelTurn& tr = turns_[turnCount_ ? turnCount_ - 1 : 0];
      const int m = (tr.ms + 250) / 500;
      const bool on = t < MOVE_DELAY_MS || (t / 300) % 2 == 0 || t > MOVE_DELAY_MS + 3 * 600;
      for (int j = 0; j < LOW_COUNT; j++) {
        const int i = lowLed(side_, j);
        if (j < m && j < n) {
          col[i] = cs;
          lvl[i] = 1.0f;
        } else if (j < m) {
          col[i] = {255, 0, 0};
          lvl[i] = 0.9f;
        } else if (j < n) {
          col[i] = cs;
          lvl[i] = 0.12f;
        }
        if (tr.points == 3 && j < m && on) white[i] = 0.4f;
      }
    }
  }

  // Farbe × Pegel, dann Helligkeit, dann Stromgrenze über das ganze Bild
  uint32_t sum = 0;
  for (int i = 0; i < N; i++) {
    const float l = clamp01(lvl[i]), wh = clamp01(white[i]) * 255.0f;
    const float r = col[i].r * l + wh, g = col[i].g * l + wh, b = col[i].b * l + wh;
    const Rgb full = {(uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(b > 255 ? 255 : b)};
    px[i] = color::scale(full, brightness);
    sum += (uint32_t)px[i].r + px[i].g + px[i].b;
  }
  const uint32_t ma = sum * app::LED_MA_PER_CHANNEL / 255;
  if (ma > app::LED_CURRENT_LIMIT_MA) {
    const uint8_t f = (uint8_t)((uint32_t)255 * app::LED_CURRENT_LIMIT_MA / ma);
    for (int i = 0; i < N; i++) px[i] = color::scale(px[i], f);
  }
  return true;
}

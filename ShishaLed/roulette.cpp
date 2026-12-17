#include "roulette.h"

#include <math.h>
#include <string.h>

#include "time_util.h"
#include "utf8_util.h"

namespace {

constexpr uint8_t N = (uint8_t)app::LED_COUNT;
static_assert(app::LED_COUNT <= 255, "LED-Index passt in uint8_t");
static_assert(app::LED_COUNT / app::ROU_MAX_PLAYERS >= 2, "jedes Segment braucht mindestens 2 LEDs");

// Spielerfarben, Index = color in der API. Die Web-App (web/index.html, ROU_COLORS) nutzt dieselbe
// Reihenfolge. Satt und gut unterscheidbar auf WS2812.
constexpr Rgb PALETTE[app::ROU_MAX_PLAYERS] = {
    {255, 0, 0},    // 0 Rot
    {255, 110, 0},  // 1 Orange
    {255, 220, 0},  // 2 Gelb
    {0, 255, 40},   // 3 Grün
    {0, 210, 255},  // 4 Türkis
    {0, 40, 255},   // 5 Blau
    {160, 0, 255},  // 6 Lila
    {255, 0, 150},  // 7 Pink
};
// Vergabereihenfolge: Nachbarsegmente sollen sich deutlich unterscheiden
constexpr uint8_t COLOR_ORDER[app::ROU_MAX_PLAYERS] = {0, 5, 3, 2, 6, 4, 1, 7};

constexpr uint8_t WAIT_CAP = 4;           // Fairness: Gewicht 1 + min(wait, 4)
constexpr uint32_t BLINK_MS = 1500;       // Ergebnis: Segment blinkt 3 ×
constexpr uint32_t SWEEP_MS = 800;        // … dann füllt die Farbe den Ring
constexpr uint32_t BREATH_MS = 2400;      // … und atmet

bool validId(const char* id, size_t len) {
  if (!id || len != app::ROU_ID_LEN) return false;
  for (size_t i = 0; i < len; i++) {
    const char c = id[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'))) return false;
  }
  return true;
}

// Gleicher Name ohne Rücksicht auf Groß/klein (nur ASCII; Umlaute müssen exakt gleich sein)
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

// Abstand der LED i vom Segment [first, first+count) im Kreis; 0 = im Segment
uint8_t distToSegment(uint8_t i, uint8_t first, uint8_t count) {
  const uint8_t rel = (uint8_t)((i + N - first) % N);
  if (rel < count) return 0;
  const uint8_t after = (uint8_t)(rel - count + 1);
  const uint8_t before = (uint8_t)(N - rel);
  return after < before ? after : before;
}

}  // namespace

Rgb rouColor(uint8_t idx) { return PALETTE[idx % app::ROU_MAX_PLAYERS]; }

const char* rouStateName(RouState s) {
  switch (s) {
    case RouState::Off: return "off";
    case RouState::Ready: return "ready";
    case RouState::Spinning: return "spinning";
    case RouState::Result: return "result";
  }
  return "off";
}

// ---- Zufall: xorshift32, beim Start aus dem Hardware-Zufall, bei jedem Dreh mit der Zeit gemischt ----

Roulette::Roulette() = default;

void Roulette::seed(uint32_t s) {
  rng_ = s ^ 0x9E3779B9u;
  if (!rng_) rng_ = 1;
}

uint32_t Roulette::next() {
  uint32_t x = rng_;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rng_ = x;
  return x;
}

void Roulette::mix(uint32_t v) {
  rng_ ^= v * 2654435761u;
  if (!rng_) rng_ = 1;
  next();
}

// ---- Hilfen ----

void Roulette::touch(uint32_t now) {
  lastAction_ = now;
  if (asleep_) {
    asleep_ = false;
    version_++;
  }
}

void Roulette::startGame() {
  state_ = RouState::Ready;
  asleep_ = false;
  deckSeed_ = next();
  cardNo_ = 0;
  ballLed_ = (uint8_t)(next() % N);
}

uint8_t Roulette::freeColor() const {
  for (uint8_t k = 0; k < app::ROU_MAX_PLAYERS; k++) {
    const uint8_t c = COLOR_ORDER[k];
    bool used = false;
    for (uint8_t i = 0; i < count_; i++) used = used || players_[i].color == c;
    if (!used) return c;
  }
  return 0;  // nicht erreichbar: höchstens so viele Spieler wie Farben
}

int Roulette::findPlayer(const char* id) const {
  if (!id) return -1;
  for (uint8_t i = 0; i < count_; i++) {
    if (!strcmp(players_[i].id, id)) return i;
  }
  return -1;
}

int Roulette::winnerIndex() const {
  if (state_ != RouState::Spinning && state_ != RouState::Result) return -1;
  return findPlayer(spin_.winner);
}

void Roulette::segment(uint8_t i, uint8_t* first, uint8_t* count) const {
  if (count_ == 0 || i >= count_) {
    *first = 0;
    *count = 0;
    return;
  }
  const uint8_t a = (uint8_t)((uint32_t)i * N / count_);
  const uint8_t b = (uint8_t)((uint32_t)(i + 1) * N / count_);
  *first = a;
  *count = (uint8_t)(b - a);
}

uint8_t Roulette::ownerOf(uint8_t led) const {
  uint8_t i = 0;
  while (i + 1 < count_ && (uint32_t)(i + 1) * N / count_ <= led) i++;
  return i;
}

uint32_t Roulette::spinElapsed(uint32_t now) const {
  if (state_ != RouState::Spinning) return spin_.durationMs;
  const uint32_t t = elapsed(now, spin_.startMs);
  return t < spin_.durationMs ? t : spin_.durationMs;
}

uint32_t Roulette::resultElapsed(uint32_t now) const {
  return state_ == RouState::Result ? elapsed(now, resultMs_) : 0;
}

uint32_t Roulette::sleepInMs(uint32_t now) const {
  if (state_ == RouState::Off || asleep_) return 0;
  const uint32_t t = elapsed(now, lastAction_);
  return t < app::ROU_SLEEP_MS ? app::ROU_SLEEP_MS - t : 0;
}

// ---- Spieler ----

RouErr Roulette::join(uint32_t now, const char* id, size_t idLen, const char* name, size_t nameLen, bool guest,
                      int32_t color) {
  if (!validId(id, idLen)) return RouErr::InvalidId;
  if (color < -1 || color >= (int32_t)app::ROU_MAX_PLAYERS) return RouErr::OutOfRange;
  char nm[app::NAME_BUF];
  if (utf8::normalizeName(name, nameLen, app::NAME_MAX_CODEPOINTS, "", nm, sizeof(nm)) != utf8::NameResult::Ok) {
    return RouErr::InvalidName;
  }
  char idz[app::ROU_ID_LEN + 1];
  memcpy(idz, id, app::ROU_ID_LEN);
  idz[app::ROU_ID_LEN] = '\0';
  const int self = findPlayer(idz);
  for (uint8_t i = 0; i < count_; i++) {
    if ((int)i == self) continue;
    if (sameName(players_[i].name, nm)) return RouErr::NameTaken;
    if (color >= 0 && players_[i].color == color) return RouErr::ColorTaken;
  }

  if (self >= 0) {  // Name oder Farbe ändern
    RouPlayer& p = players_[self];
    copyStr(p.name, nm, sizeof(p.name));
    if (color >= 0) p.color = (uint8_t)color;
  } else {
    // Neue Spieler verschieben die Segmente; während das Rad dreht, stünde es dann im falschen.
    if (state_ == RouState::Spinning) return RouErr::Busy;
    if (count_ >= app::ROU_MAX_PLAYERS) return RouErr::Full;
    if (state_ == RouState::Off) startGame();
    RouPlayer& p = players_[count_];
    p = RouPlayer();
    copyStr(p.id, idz, sizeof(p.id));
    copyStr(p.name, nm, sizeof(p.name));
    p.color = color >= 0 ? (uint8_t)color : freeColor();
    p.guest = guest;
    count_++;
    copyStr(flashId_, idz, sizeof(flashId_));
    flashMs_ = now;
  }
  touch(now);
  version_++;
  return RouErr::None;
}

RouErr Roulette::leave(uint32_t now, const char* id, size_t idLen) {
  if (!validId(id, idLen)) return RouErr::InvalidId;
  char idz[app::ROU_ID_LEN + 1];
  memcpy(idz, id, app::ROU_ID_LEN);
  idz[app::ROU_ID_LEN] = '\0';
  const int idx = findPlayer(idz);
  if (idx < 0) return RouErr::None;
  if (state_ == RouState::Spinning) return RouErr::Busy;
  const bool wasWinner = state_ == RouState::Result && !strcmp(spin_.winner, idz);
  for (uint8_t i = (uint8_t)idx; i + 1 < count_; i++) players_[i] = players_[i + 1];
  count_--;
  players_[count_] = RouPlayer();
  if (count_ == 0) {
    state_ = RouState::Off;
    asleep_ = false;
  } else if (wasWinner) {
    state_ = RouState::Ready;  // Aufgabe entfällt
  }
  touch(now);
  version_++;
  return RouErr::None;
}

void Roulette::end() {
  for (uint8_t i = 0; i < count_; i++) players_[i] = RouPlayer();
  count_ = 0;
  state_ = RouState::Off;
  asleep_ = false;
  flashId_[0] = '\0';
  version_++;
}

// ---- Runde ----

RouErr Roulette::spin(uint32_t now, RouBy by) {
  if (state_ == RouState::Spinning) return RouErr::Busy;
  if (state_ == RouState::Result) return RouErr::RoundOpen;
  if (state_ == RouState::Off || count_ < 2) return RouErr::TooFew;
  touch(now);
  mix(now);

  // Gewinner: fair = Gewicht 1 + Runden seit dem letzten Mal (höchstens 5), sonst gleich verteilt
  uint32_t w[app::ROU_MAX_PLAYERS], total = 0;
  for (uint8_t i = 0; i < count_; i++) {
    const uint8_t k = players_[i].wait < WAIT_CAP ? players_[i].wait : WAIT_CAP;
    w[i] = settings_.fair ? 1u + k : 1u;
    total += w[i];
  }
  uint32_t r = next() % total;
  uint8_t win = 0;
  while (r >= w[win]) r -= w[win++];

  // Ziel-LED im Segment, nicht am Rand, damit es auf Ring und Handy eindeutig aussieht
  uint8_t first, cnt;
  segment(win, &first, &cnt);
  const uint8_t to = cnt >= 3 ? (uint8_t)(first + 1 + next() % (cnt - 2)) : (uint8_t)(first + next() % cnt);

  spin_.seq++;
  spin_.startMs = now;
  spin_.durationMs = app::ROU_SPIN_MIN_MS + next() % (app::ROU_SPIN_VAR_MS + 1);
  spin_.fromLed = ballLed_;
  spin_.toLed = to;
  spin_.turns = (uint8_t)(app::ROU_SPIN_MIN_TURNS + next() % 2);
  spin_.by = by;
  copyStr(spin_.winner, players_[win].id, sizeof(spin_.winner));
  cardNo_++;
  state_ = RouState::Spinning;
  version_++;
  return RouErr::None;
}

bool Roulette::onPullStarted(uint32_t now) {
  if (state_ != RouState::Ready || asleep_ || !settings_.pullSpin || count_ < 2) return false;
  return spin(now, RouBy::Pull) == RouErr::None;
}

RouErr Roulette::done(uint32_t now, uint32_t seq) {
  if (state_ != RouState::Result || seq != spin_.seq) return RouErr::Stale;
  touch(now);
  const int w = winnerIndex();
  if (w >= 0 && players_[w].done < 0xFFFF) players_[w].done++;
  state_ = RouState::Ready;
  version_++;
  return RouErr::None;
}

RouErr Roulette::joker(uint32_t now, uint32_t seq) {
  if (state_ != RouState::Result || seq != spin_.seq) return RouErr::Stale;
  const int w = winnerIndex();
  if (w < 0 || players_[w].jokersUsed >= settings_.jokers) return RouErr::NoJokers;
  touch(now);
  players_[w].jokersUsed++;
  cardNo_++;
  version_++;
  return RouErr::None;
}

void Roulette::wake(uint32_t now) { touch(now); }

RouErr Roulette::applySettings(uint32_t now, const RouSettingsPatch& p) {
  if (!(p.hasPullSpin || p.hasFair || p.hasJokers || p.hasCats)) return RouErr::EmptyPatch;
  if (p.hasJokers && (p.jokers < 0 || p.jokers > app::ROU_MAX_JOKERS)) return RouErr::OutOfRange;
  if (p.hasCats && (p.cats < 1 || p.cats > 0xFFFF)) return RouErr::OutOfRange;
  if (p.hasPullSpin) settings_.pullSpin = p.pullSpin;
  if (p.hasFair) settings_.fair = p.fair;
  if (p.hasJokers) settings_.jokers = (uint8_t)p.jokers;
  if (p.hasCats) settings_.cats = (uint16_t)p.cats;
  touch(now);
  version_++;
  return RouErr::None;
}

RouErr Roulette::addCard(uint32_t now, const char* text, size_t len, uint16_t* newId) {
  char buf[app::ROU_CARD_BUF];
  if (utf8::normalizeName(text, len, app::ROU_CARD_MAX_CODEPOINTS, "", buf, sizeof(buf)) != utf8::NameResult::Ok) {
    return RouErr::InvalidCard;
  }
  size_t cps = 0;
  utf8::validate(buf, strlen(buf), &cps);
  if (cps < app::ROU_CARD_MIN_CODEPOINTS) return RouErr::InvalidCard;
  if (cardCount_ >= app::ROU_MAX_CARDS) return RouErr::CardsFull;
  RouCard& c = cards_[cardCount_++];
  nextCardId_++;
  if (nextCardId_ == 0) nextCardId_ = 1;
  c.id = nextCardId_;
  copyStr(c.text, buf, sizeof(c.text));
  if (newId) *newId = c.id;
  touch(now);
  cardsVersion_++;
  version_++;
  return RouErr::None;
}

void Roulette::removeCard(uint32_t now, uint16_t id) {
  for (uint8_t i = 0; i < cardCount_; i++) {
    if (cards_[i].id != id) continue;
    for (uint8_t k = i; k + 1 < cardCount_; k++) cards_[k] = cards_[k + 1];
    cardCount_--;
    cards_[cardCount_] = RouCard();
    touch(now);
    cardsVersion_++;
    version_++;
    return;
  }
}

void Roulette::tick(uint32_t now) {
  if (state_ == RouState::Spinning && elapsed(now, spin_.startMs) >= spin_.durationMs) {
    state_ = RouState::Result;
    resultMs_ = now;
    ballLed_ = spin_.toLed;
    for (uint8_t i = 0; i < count_; i++) {
      RouPlayer& p = players_[i];
      if (!strcmp(p.id, spin_.winner)) {
        if (p.picks < 0xFFFF) p.picks++;
        p.wait = 0;
      } else if (p.wait < 250) {
        p.wait++;
      }
    }
    version_++;
  }
  if (state_ != RouState::Off && !asleep_ && elapsed(now, lastAction_) >= app::ROU_SLEEP_MS) {
    asleep_ = true;
    version_++;
  }
}

// ---- Ring ----

bool Roulette::render(uint32_t now, uint8_t brightness, bool pullShown, Rgb* px) const {
  if (state_ == RouState::Off || asleep_ || count_ == 0) return false;
  if (state_ == RouState::Ready && pullShown) return false;

  float lvl[N], white[N];
  Rgb col[N];
  for (uint8_t i = 0; i < N; i++) {
    col[i] = PALETTE[players_[ownerOf(i)].color];
    lvl[i] = 0;
    white[i] = 0;
  }

  if (state_ == RouState::Ready) {
    // Segmente ruhig, dazu ein langsamer Lichtschein „zieh, dann dreht es“
    const bool glint = settings_.pullSpin && count_ >= 2;
    const float g = (float)(now % 4000) * N / 4000.0f;
    const int fl = findPlayer(flashId_);
    const uint32_t ft = elapsed(now, flashMs_);
    for (uint8_t i = 0; i < N; i++) {
      lvl[i] = 0.28f;
      if (glint) {
        float d = fabsf((float)i - g);
        if (d > N / 2.0f) d = N - d;
        if (d < 2.0f) lvl[i] += 0.5f * (1.0f - d / 2.0f);
      }
      if (fl >= 0 && ft < app::ROU_JOIN_FX_MS && ownerOf(i) == fl) {
        const bool on = (ft / 250) % 2 == 0;
        lvl[i] = on ? 1.0f : 0.12f;
        white[i] = on ? 0.45f : 0.0f;
      }
    }
  } else if (state_ == RouState::Spinning) {
    // Lichtpunkt läuft mit kubischem Auslaufen von fromLed über turns Runden zu toLed
    const float dur = (float)spin_.durationMs;
    const float x = clamp01((float)elapsed(now, spin_.startMs) / dur);
    const float inv = 1.0f - x;
    const float dist = (float)spin_.turns * N + (float)((spin_.toLed + N - spin_.fromLed) % N);
    const float pos = (float)spin_.fromLed + dist * (1.0f - inv * inv * inv);
    const float speed = 3.0f * dist * inv * inv / dur * 1000.0f;  // LEDs pro Sekunde
    const float tail = speed / 12.0f > 4.0f ? 4.0f : speed / 12.0f;
    for (uint8_t i = 0; i < N; i++) {
      const float d = fmodf(pos - (float)i + 8.0f * N, (float)N);  // so weit ist der Kopf voraus
      float head = 0;
      if (d < 1.0f) head = 1.0f - d;
      else if (d > N - 1.0f) head = d - (N - 1.0f);
      float t = 0;
      if (tail > 0.2f && d >= 1.0f && d < 1.0f + tail) t = 0.55f * (1.0f - (d - 1.0f) / tail);
      float v = 0.12f;
      if (head > v) v = head;
      if (t > v) v = t;
      lvl[i] = v;
      white[i] = 0.35f * head;
    }
  } else {  // Result
    const int w = winnerIndex();
    if (w < 0) return false;
    uint8_t first, cnt;
    segment((uint8_t)w, &first, &cnt);
    const Rgb wc = PALETTE[players_[w].color];
    const uint32_t t = elapsed(now, resultMs_);
    for (uint8_t i = 0; i < N; i++) {
      const uint8_t d = distToSegment(i, first, cnt);
      col[i] = wc;
      if (t < BLINK_MS) {
        const bool on = t % 500 < 300;
        lvl[i] = d == 0 ? (on ? 1.0f : 0.1f) : 0.0f;
        white[i] = d == 0 && on ? 0.25f : 0.0f;
      } else if (t < BLINK_MS + SWEEP_MS) {
        const float r = (float)(t - BLINK_MS) * (N / 2.0f + 1.0f) / SWEEP_MS;
        lvl[i] = (float)d <= r ? 1.0f : 0.0f;
      } else {
        const float ph = (float)((t - BLINK_MS - SWEEP_MS) % BREATH_MS) / BREATH_MS;
        const float k = 0.5f + 0.5f * cosf(6.2831853f * ph);
        lvl[i] = d == 0 ? 1.0f : 0.35f + 0.5f * k;
      }
    }
  }

  // Farbe × Pegel, dann Helligkeit, dann Stromgrenze über das ganze Bild
  uint32_t sum = 0;
  for (uint8_t i = 0; i < N; i++) {
    const float l = clamp01(lvl[i]), wh = clamp01(white[i]) * 255.0f;
    const float r = col[i].r * l + wh, g = col[i].g * l + wh, b = col[i].b * l + wh;
    const Rgb full = {(uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(b > 255 ? 255 : b)};
    px[i] = color::scale(full, brightness);
    sum += (uint32_t)px[i].r + px[i].g + px[i].b;
  }
  const uint32_t ma = sum * app::LED_MA_PER_CHANNEL / 255;
  if (ma > app::LED_CURRENT_LIMIT_MA) {
    const uint8_t f = (uint8_t)((uint32_t)255 * app::LED_CURRENT_LIMIT_MA / ma);
    for (uint8_t i = 0; i < N; i++) px[i] = color::scale(px[i], f);
  }
  return true;
}

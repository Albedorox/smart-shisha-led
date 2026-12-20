#include "feel.h"

#include <math.h>
#include <string.h>

#include "roulette.h"  // rouColor: gleiche Spielerfarben wie beim Roulette
#include "time_util.h"
#include "utf8_util.h"

namespace {

constexpr uint8_t N = (uint8_t)app::LED_COUNT;
constexpr uint8_t K = app::FEEL_SCALE_LEDS;
static_assert(app::LED_COUNT == 24, "Skala und Lücke sind für 24 LEDs ausgelegt");
static_assert(app::FEEL_SCALE_LEDS + 3 == app::LED_COUNT, "unten bleiben 3 LEDs für den Hellseher");
static_assert(app::FEEL_MAX_PLAYERS <= app::ROU_MAX_PLAYERS, "Farben kommen aus der Roulette-Palette");
static_assert(app::FEEL_MAX_ROUNDS * 4 <= 255, "Höchstwert passt in uint8_t");

constexpr uint8_t COLOR_ORDER[8] = {0, 5, 3, 2, 6, 4, 1, 7};
constexpr uint8_t GAP[3] = {11, 12, 13};  // unten, zwischen den Skalenenden

constexpr Rgb LEFT = {30, 90, 255};    // Blau …
constexpr Rgb RIGHT = {255, 60, 10};   // … nach Rotorange
constexpr Rgb ZONE2 = {0, 170, 90};
constexpr Rgb ZONE3 = {255, 150, 0};
constexpr Rgb ZONE4 = {255, 225, 130};
constexpr Rgb GOLD = {255, 180, 20};
constexpr Rgb MISS = {255, 20, 0};
constexpr Rgb TEAM[2] = {{0, 200, 255}, {255, 0, 150}};

constexpr uint32_t JOIN_FX_MS = 1500;

bool validId(const char* id, size_t len) {
  if (!id || len != app::ROU_ID_LEN) return false;
  for (size_t i = 0; i < len; i++) {
    const char c = id[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'))) return false;
  }
  return true;
}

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

float breath(uint32_t t, uint32_t period) {
  return 0.5f + 0.5f * cosf(6.2831853f * (float)(t % period) / (float)period);
}

Rgb mix(Rgb a, Rgb b, float f) {
  return {(uint8_t)(a.r + (b.r - a.r) * f), (uint8_t)(a.g + (b.g - a.g) * f), (uint8_t)(a.b + (b.b - a.b) * f)};
}

Rgb wheel(uint8_t p) {
  if (p < 85) return {(uint8_t)(255 - p * 3), (uint8_t)(p * 3), 0};
  if (p < 170) {
    p -= 85;
    return {0, (uint8_t)(255 - p * 3), (uint8_t)(p * 3)};
  }
  p -= 170;
  return {(uint8_t)(p * 3), 0, (uint8_t)(255 - p * 3)};
}

uint8_t zoneOf(float d) {
  return d <= app::FEEL_ZONE4 ? 4 : d <= app::FEEL_ZONE3 ? 3 : d <= app::FEEL_ZONE2 ? 2 : 0;
}

Rgb zoneColor(uint8_t z) { return z == 4 ? ZONE4 : z == 3 ? ZONE3 : ZONE2; }

// Skalenposition der LED k (0 … K−1) in 0 … 100
float posOf(uint8_t k) { return (float)k * app::FEEL_POS_MAX / (K - 1); }

// Gewicht des Zeigers auf LED k (weich zwischen zwei LEDs)
float pointerW(uint8_t k, uint8_t pos) {
  const float f = (float)pos * (K - 1) / app::FEEL_POS_MAX;
  const float d = fabsf((float)k - f);
  return d < 1.0f ? 1.0f - d : 0.0f;
}

}  // namespace

Feel::Feel() = default;

void Feel::seed(uint32_t s) {
  rng_ = s ^ 0x2545F491u;
  if (!rng_) rng_ = 1;
}

uint32_t Feel::next32() {
  uint32_t x = rng_;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rng_ = x;
  return x;
}

uint8_t Feel::pointsFor(uint8_t target, uint8_t pos) {
  const uint8_t d = target > pos ? target - pos : pos - target;
  return zoneOf(d);
}

uint8_t Feel::scaleLed(uint8_t k) const {
  const uint8_t led = (uint8_t)((app::FEEL_SCALE_FIRST + k) % N);
  return settings_.mirror ? (uint8_t)((N - led) % N) : led;
}

// ---- Hilfen ----

void Feel::touch(uint32_t now) {
  lastAction_ = now;
  if (asleep_) {
    asleep_ = false;
    version_++;
  }
}

void Feel::setState(uint32_t now, FeelState s) {
  state_ = s;
  stateMs_ = now;
  version_++;
}

uint8_t Feel::freeColor() const {
  for (uint8_t k = 0; k < 8; k++) {
    const uint8_t c = COLOR_ORDER[k];
    bool used = false;
    for (uint8_t i = 0; i < count_; i++) used = used || players_[i].color == c;
    if (!used) return c;
  }
  return 0;
}

int Feel::findById(const char* id) const {
  if (!id) return -1;
  for (uint8_t i = 0; i < count_; i++) {
    if (!strcmp(players_[i].id, id)) return i;
  }
  return -1;
}

int Feel::findByUid(uint8_t uid) const {
  if (!uid) return -1;
  for (uint8_t i = 0; i < count_; i++) {
    if (players_[i].uid == uid) return i;
  }
  return -1;
}

int Feel::idx(const char* id, size_t len) const {
  if (!validId(id, len)) return -1;
  char idz[app::ROU_ID_LEN + 1];
  memcpy(idz, id, app::ROU_ID_LEN);
  idz[app::ROU_ID_LEN] = '\0';
  return findById(idz);
}

uint8_t Feel::teamSize(uint8_t t) const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < count_; i++) n += players_[i].team == t ? 1 : 0;
  return n;
}

bool Feel::enough() const {
  if (state_ == FeelState::Off) return false;
  if (settings_.teams) return teamSize(0) >= 2 && teamSize(1) >= 2;
  return count_ >= app::FEEL_MIN_PLAYERS;
}

bool Feel::canGuess(int i) const {
  if (i < 0 || i == seer_) return false;
  return !settings_.teams || players_[i].team == seerTeam();
}

bool Feel::ready() const { return state_ == FeelState::Locked && (!settings_.teams || side_ >= 0); }

uint32_t Feel::autoInMs(uint32_t now) const {
  if (!readySeen_ || state_ != FeelState::Locked) return 0;
  const uint32_t t = elapsed(now, readyMs_);
  return t < app::FEEL_AUTO_MS ? app::FEEL_AUTO_MS - t : 1;
}

uint32_t Feel::stateElapsed(uint32_t now) const { return state_ == FeelState::Off ? 0 : elapsed(now, stateMs_); }

uint32_t Feel::sleepInMs(uint32_t now) const {
  if (state_ == FeelState::Off || asleep_) return 0;
  const uint32_t t = elapsed(now, lastAction_);
  return t < app::FEEL_SLEEP_MS ? app::FEEL_SLEEP_MS - t : 0;
}

void Feel::segment(uint8_t i, uint8_t* first, uint8_t* count) const {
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

uint8_t Feel::ownerOf(uint8_t led) const {
  uint8_t i = 0;
  while (i + 1 < count_ && (uint32_t)(i + 1) * N / count_ <= led) i++;
  return i;
}

// Reihum: der erste Spieler (im Team des Zuges) mit einer uid größer als die des letzten Hellsehers.
// Die Spieler stehen in Beitrittsreihenfolge, die uid wächst mit ihr.
int Feel::nextSeer() const {
  const uint8_t t = settings_.teams ? (uint8_t)((turn_ + 1) % 2) : 0;  // Runde 1 → Team A
  const uint8_t last = lastSeerUid_[t];
  int first = -1;
  for (uint8_t i = 0; i < count_; i++) {
    if (settings_.teams && players_[i].team != t) continue;
    if (first < 0) first = i;
    if (players_[i].uid > last) return i;
  }
  return first;
}

void Feel::deal(uint32_t now) {
  seer_ = nextSeer();
  if (seer_ >= 0) lastSeerUid_[settings_.teams ? players_[seer_].team : 0] = players_[seer_].uid;
  rng_ ^= now * 2654435761u;
  if (!rng_) rng_ = 1;
  target_ = (uint8_t)(app::FEEL_TARGET_MIN + next32() % (app::FEEL_TARGET_MAX - app::FEEL_TARGET_MIN + 1));
  pos_ = app::FEEL_POS_MAX / 2;
  mover_ = 0;
  side_ = -1;
  sideBy_ = 0;
  clue_[0] = '\0';
  readySeen_ = false;
}

void Feel::resetPartie() {
  partie_++;
  turn_ = 0;
  turnCount_ = 0;
  score_[0] = score_[1] = 0;
  newBest_ = false;
}

// ---- Spieler ----

FeelErr Feel::join(uint32_t now, const char* id, size_t idLen, const char* name, size_t nameLen, int32_t color,
                   int32_t team) {
  if (!validId(id, idLen)) return FeelErr::InvalidId;
  if (color < -1 || color >= (int32_t)app::FEEL_MAX_PLAYERS) return FeelErr::OutOfRange;
  if (team < -1 || team > 1) return FeelErr::OutOfRange;
  char nm[app::NAME_BUF];
  if (utf8::normalizeName(name, nameLen, app::NAME_MAX_CODEPOINTS, "", nm, sizeof(nm)) != utf8::NameResult::Ok) {
    return FeelErr::InvalidName;
  }
  char idz[app::ROU_ID_LEN + 1];
  memcpy(idz, id, app::ROU_ID_LEN);
  idz[app::ROU_ID_LEN] = '\0';
  const int self = findById(idz);
  for (uint8_t i = 0; i < count_; i++) {
    if ((int)i == self) continue;
    if (sameName(players_[i].name, nm)) return FeelErr::NameTaken;
    if (color >= 0 && players_[i].color == color) return FeelErr::ColorTaken;
  }
  const bool midRound = state_ == FeelState::Guess || state_ == FeelState::Locked || state_ == FeelState::Reveal;

  if (self >= 0) {
    FeelPlayer& p = players_[self];
    // Teamwechsel mitten in der Runde würde verschieben, wer schieben und wer tippen darf
    if (team >= 0 && team != p.team && midRound) return FeelErr::Busy;
    copyStr(p.name, nm, sizeof(p.name));
    if (color >= 0) p.color = (uint8_t)color;
    if (team >= 0) p.team = (uint8_t)team;
  } else {
    if (state_ == FeelState::Reveal) return FeelErr::Busy;
    if (count_ >= app::FEEL_MAX_PLAYERS) return FeelErr::Full;
    if (state_ == FeelState::Off) {
      state_ = FeelState::Lobby;
      asleep_ = false;
      stateMs_ = now;
    }
    uint8_t uid = nextUid_;
    do {
      uid = (uint8_t)(uid + 1);
    } while (uid == 0 || findByUid(uid) >= 0);
    nextUid_ = uid;
    FeelPlayer& p = players_[count_];
    p = FeelPlayer();
    copyStr(p.id, idz, sizeof(p.id));
    p.uid = uid;
    copyStr(p.name, nm, sizeof(p.name));
    p.color = color >= 0 ? (uint8_t)color : freeColor();
    p.team = team >= 0 ? (uint8_t)team : (teamSize(1) < teamSize(0) ? 1 : 0);
    count_++;
    copyStr(flashId_, idz, sizeof(flashId_));
    flashMs_ = now;
  }
  touch(now);
  version_++;
  return FeelErr::None;
}

FeelErr Feel::remove(uint32_t now, uint8_t uid) {
  const int r = findByUid(uid);
  if (r < 0) return FeelErr::None;
  if (state_ == FeelState::Reveal) return FeelErr::Busy;
  const bool wasSeer = r == seer_;
  for (uint8_t i = (uint8_t)r; i + 1 < count_; i++) players_[i] = players_[i + 1];
  count_--;
  players_[count_] = FeelPlayer();
  if (seer_ > r) seer_--;
  else if (wasSeer) seer_ = -1;

  if (count_ == 0) {
    end();
    return FeelErr::None;
  }
  const bool midRound = state_ == FeelState::Guess || state_ == FeelState::Locked;
  if (midRound && !enough()) {
    // Runde abbrechen, sie zählt nicht: mit „Los“ geht es mit derselben Rundennummer weiter
    if (turn_) turn_--;
    seer_ = -1;
    setState(now, FeelState::Lobby);
  } else if (midRound && wasSeer) {
    // Hellseher weg: neuer Hellseher und neues Ziel, gleiche Karte
    round_++;
    deal(now);
    setState(now, FeelState::Guess);
  } else if (midRound && settings_.teams && state_ == FeelState::Locked && sideBy_ == uid) {
    side_ = -1;
    sideBy_ = 0;
    readySeen_ = false;
  }
  touch(now);
  version_++;
  return FeelErr::None;
}

void Feel::end() {
  for (uint8_t i = 0; i < count_; i++) players_[i] = FeelPlayer();
  count_ = 0;
  state_ = FeelState::Off;
  asleep_ = false;
  seer_ = -1;
  turn_ = 0;
  turnCount_ = 0;
  score_[0] = score_[1] = 0;
  best_ = 0;
  newBest_ = false;
  readySeen_ = false;
  lastSeerUid_[0] = lastSeerUid_[1] = 0;
  flashId_[0] = '\0';
  version_++;
}

// ---- Runde ----

FeelErr Feel::next(uint32_t now, uint32_t round, uint16_t q) {
  if (state_ == FeelState::Reveal) return FeelErr::Busy;
  if (state_ == FeelState::Guess || state_ == FeelState::Locked) return FeelErr::WrongState;
  if (!enough()) return FeelErr::TooFew;
  if (round != round_) return FeelErr::Stale;
  if (q > app::FEEL_Q_MAX) return FeelErr::InvalidCard;
  touch(now);
  if (state_ == FeelState::Over || partie_ == 0 || turn_ >= settings_.rounds) resetPartie();
  turn_++;
  round_++;
  q_ = q;
  deal(now);
  setState(now, FeelState::Guess);
  return FeelErr::None;
}

FeelErr Feel::card(uint32_t now, const char* id, size_t idLen, uint32_t round, uint16_t q) {
  if (!validId(id, idLen)) return FeelErr::InvalidId;
  if (round != round_) return FeelErr::Stale;
  if (state_ != FeelState::Guess) return FeelErr::WrongState;
  const int i = idx(id, idLen);
  if (i < 0) return FeelErr::NotPlayer;
  if (i != seer_) return FeelErr::NotPsychic;
  if (q > app::FEEL_Q_MAX) return FeelErr::InvalidCard;
  touch(now);
  q_ = q;
  clue_[0] = '\0';
  pos_ = app::FEEL_POS_MAX / 2;
  mover_ = 0;
  version_++;
  return FeelErr::None;
}

FeelErr Feel::clue(uint32_t now, const char* id, size_t idLen, uint32_t round, const char* text, size_t len) {
  if (!validId(id, idLen)) return FeelErr::InvalidId;
  if (round != round_) return FeelErr::Stale;
  if (state_ != FeelState::Guess) return FeelErr::WrongState;
  const int i = idx(id, idLen);
  if (i < 0) return FeelErr::NotPlayer;
  if (i != seer_) return FeelErr::NotPsychic;
  char buf[app::FEEL_CLUE_BUF];
  const utf8::NameResult r = utf8::normalizeName(text, len, app::FEEL_CLUE_MAX_CODEPOINTS, "", buf, sizeof(buf));
  if (r == utf8::NameResult::Invalid) return FeelErr::InvalidClue;
  touch(now);
  copyStr(clue_, r == utf8::NameResult::Ok ? buf : "", sizeof(clue_));
  version_++;
  return FeelErr::None;
}

FeelErr Feel::move(uint32_t now, const char* id, size_t idLen, uint32_t round, int32_t pos) {
  if (!validId(id, idLen)) return FeelErr::InvalidId;
  if (round != round_) return FeelErr::Stale;
  if (state_ != FeelState::Guess) return FeelErr::WrongState;
  const int i = idx(id, idLen);
  if (i < 0) return FeelErr::NotPlayer;
  if (i == seer_) return FeelErr::Psychic;
  if (!canGuess(i)) return FeelErr::WrongTeam;
  if (pos < 0 || pos > app::FEEL_POS_MAX) return FeelErr::OutOfRange;
  touch(now);
  if (pos_ != pos || mover_ != players_[i].uid) {
    pos_ = (uint8_t)pos;
    mover_ = players_[i].uid;
    version_++;
  }
  return FeelErr::None;
}

FeelErr Feel::lock(uint32_t now, const char* id, size_t idLen, uint32_t round) {
  if (!validId(id, idLen)) return FeelErr::InvalidId;
  if (round != round_) return FeelErr::Stale;
  if (state_ == FeelState::Locked) return FeelErr::None;  // zwei Handys gleichzeitig: kein Fehler
  if (state_ != FeelState::Guess) return FeelErr::WrongState;
  const int i = idx(id, idLen);
  if (i < 0) return FeelErr::NotPlayer;
  if (i == seer_) return FeelErr::Psychic;
  if (!canGuess(i)) return FeelErr::WrongTeam;
  touch(now);
  side_ = -1;
  sideBy_ = 0;
  readySeen_ = !settings_.teams;
  readyMs_ = now;
  setState(now, FeelState::Locked);
  return FeelErr::None;
}

FeelErr Feel::unlock(uint32_t now, const char* id, size_t idLen, uint32_t round) {
  if (!validId(id, idLen)) return FeelErr::InvalidId;
  if (round != round_) return FeelErr::Stale;
  if (state_ != FeelState::Locked) return FeelErr::WrongState;
  const int i = idx(id, idLen);
  if (i < 0) return FeelErr::NotPlayer;
  if (i == seer_) return FeelErr::Psychic;
  if (!canGuess(i)) return FeelErr::WrongTeam;
  touch(now);
  side_ = -1;
  sideBy_ = 0;
  readySeen_ = false;
  setState(now, FeelState::Guess);
  return FeelErr::None;
}

FeelErr Feel::side(uint32_t now, const char* id, size_t idLen, uint32_t round, int32_t s) {
  if (!validId(id, idLen)) return FeelErr::InvalidId;
  if (round != round_) return FeelErr::Stale;
  if (!settings_.teams || state_ != FeelState::Locked) return FeelErr::WrongState;
  const int i = idx(id, idLen);
  if (i < 0) return FeelErr::NotPlayer;
  if (players_[i].team == seerTeam()) return FeelErr::WrongTeam;
  if (s < 0 || s > 1) return FeelErr::OutOfRange;
  touch(now);
  side_ = (int8_t)s;
  sideBy_ = players_[i].uid;
  if (!readySeen_) {
    readySeen_ = true;
    readyMs_ = now;
  }
  version_++;
  return FeelErr::None;
}

FeelErr Feel::reveal(uint32_t now, uint32_t round, FeelBy by) {
  if (round != round_ || state_ == FeelState::Reveal || state_ == FeelState::Result || state_ == FeelState::Over) {
    return FeelErr::Stale;
  }
  if (state_ != FeelState::Locked) return FeelErr::WrongState;
  if (!ready()) return FeelErr::NoSide;
  touch(now);
  scoreRound();
  by_ = by;
  readySeen_ = false;
  setState(now, FeelState::Reveal);
  return FeelErr::None;
}

void Feel::scoreRound() {

  points_ = pointsFor(target_, pos_);
  const bool sideRight = (side_ == 0 && target_ < pos_) || (side_ == 1 && target_ > pos_);
  sidePts_ = settings_.teams && points_ < 4 && sideRight ? 1 : 0;
  const uint8_t t = settings_.teams ? seerTeam() : 0;
  score_[t] = (uint16_t)(score_[t] + points_);
  if (settings_.teams) score_[1 - t] = (uint16_t)(score_[1 - t] + sidePts_);
  FeelTurn tr;
  tr.q = q_;
  tr.target = target_;
  tr.pos = pos_;
  tr.points = points_;
  tr.team = t;
  tr.side = settings_.teams ? side_ : -1;
  tr.sidePts = sidePts_;
  copyStr(tr.clue, clue_, sizeof(tr.clue));
  if (seer_ >= 0) {
    FeelPlayer& p = players_[seer_];
    tr.seer = p.uid;
    if (p.seer < 0xFFFF - 4) p.seer = (uint16_t)(p.seer + points_);
    if (points_ == 4 && p.bulls < 255) p.bulls++;
    if (p.turns < 255) p.turns++;
  }
  if (turnCount_ < app::FEEL_MAX_ROUNDS) turns_[turnCount_++] = tr;
}

bool Feel::onPullStarted(uint32_t now) {
  if (state_ != FeelState::Locked || asleep_ || !settings_.pullReveal || !ready()) return false;
  return reveal(now, round_, FeelBy::Pull) == FeelErr::None;
}

void Feel::wake(uint32_t now) { touch(now); }

FeelErr Feel::applySettings(uint32_t now, const FeelSettingsPatch& p) {
  if (!(p.hasPullReveal || p.hasMirror || p.hasTeams || p.hasRounds || p.hasCats)) return FeelErr::EmptyPatch;
  if (p.hasRounds && (p.rounds < app::FEEL_MIN_ROUNDS || p.rounds > app::FEEL_MAX_ROUNDS)) return FeelErr::OutOfRange;
  if (p.hasCats && (p.cats < 1 || p.cats > 0xFFFF)) return FeelErr::OutOfRange;
  const bool between = state_ == FeelState::Off || state_ == FeelState::Lobby || state_ == FeelState::Over ||
                       (state_ == FeelState::Result && turn_ >= settings_.rounds);
  if (p.hasTeams && p.teams != settings_.teams && !between) return FeelErr::Busy;
  if (p.hasPullReveal) settings_.pullReveal = p.pullReveal;
  if (p.hasMirror) settings_.mirror = p.mirror;
  if (p.hasCats) settings_.cats = (uint16_t)p.cats;
  if (p.hasTeams && p.teams != settings_.teams) {
    settings_.teams = p.teams;
    // Neue Partie, Teams abwechselnd nach Beitrittsreihenfolge
    for (uint8_t i = 0; i < count_; i++) players_[i].team = i % 2;
    turn_ = 0;
    turnCount_ = 0;
    score_[0] = score_[1] = 0;
    best_ = 0;
    newBest_ = false;
    lastSeerUid_[0] = lastSeerUid_[1] = 0;
    if (state_ == FeelState::Over || state_ == FeelState::Result) setState(now, FeelState::Lobby);
  }
  if (p.hasRounds && p.rounds != settings_.rounds) {
    settings_.rounds = (uint8_t)p.rounds;
    best_ = 0;  // der Bestwert gilt für eine Rundenzahl
    newBest_ = false;
    if (state_ == FeelState::Result && turn_ >= settings_.rounds) setState(now, FeelState::Over);
  }
  touch(now);
  version_++;
  return FeelErr::None;
}

FeelErr Feel::addCard(uint32_t now, const char* text, size_t len, uint16_t* newId) {
  if (!text) return FeelErr::InvalidCard;
  const char* bar = nullptr;
  for (size_t i = 0; i < len; i++) {
    if (text[i] == '|') {
      if (bar) return FeelErr::InvalidCard;
      bar = text + i;
    }
  }
  if (!bar) return FeelErr::InvalidCard;
  char l[app::FEEL_CARD_BUF], r[app::FEEL_CARD_BUF];
  if (utf8::normalizeName(text, (size_t)(bar - text), app::FEEL_SIDE_MAX_CODEPOINTS, "", l, sizeof(l)) !=
          utf8::NameResult::Ok ||
      utf8::normalizeName(bar + 1, len - (size_t)(bar - text) - 1, app::FEEL_SIDE_MAX_CODEPOINTS, "", r,
                          sizeof(r)) != utf8::NameResult::Ok) {
    return FeelErr::InvalidCard;
  }
  if (cardCount_ >= app::FEEL_MAX_CARDS) return FeelErr::CardsFull;
  uint16_t id = nextCardId_;
  bool used;
  do {
    id = (uint16_t)(id % (app::FEEL_Q_MAX - app::FEEL_OWN_BASE) + 1);
    used = false;
    for (uint8_t i = 0; i < cardCount_; i++) used = used || cards_[i].id == id;
  } while (used);
  nextCardId_ = id;
  FeelCard& c = cards_[cardCount_++];
  c.id = id;
  const size_t ln = strlen(l);
  memcpy(c.text, l, ln);
  c.text[ln] = '|';
  copyStr(c.text + ln + 1, r, sizeof(c.text) - ln - 1);
  if (newId) *newId = id;
  touch(now);
  cVersion_++;
  version_++;
  return FeelErr::None;
}

void Feel::removeCard(uint32_t now, uint16_t id) {
  for (uint8_t i = 0; i < cardCount_; i++) {
    if (cards_[i].id != id) continue;
    for (uint8_t k = i; k + 1 < cardCount_; k++) cards_[k] = cards_[k + 1];
    cardCount_--;
    cards_[cardCount_] = FeelCard();
    touch(now);
    cVersion_++;
    version_++;
    return;
  }
}

void Feel::tick(uint32_t now) {
  if (state_ == FeelState::Locked && readySeen_ && !asleep_ && elapsed(now, readyMs_) >= app::FEEL_AUTO_MS) {
    reveal(now, round_, FeelBy::Auto);
  }
  if (state_ == FeelState::Reveal && elapsed(now, stateMs_) >= revealMs()) {
    if (turn_ >= settings_.rounds) {
      newBest_ = !settings_.teams && score_[0] > best_;
      if (newBest_) best_ = score_[0];
      setState(now, FeelState::Over);
    } else {
      setState(now, FeelState::Result);
    }
  }
  if (state_ != FeelState::Off && state_ != FeelState::Reveal && !asleep_ &&
      elapsed(now, lastAction_) >= app::FEEL_SLEEP_MS) {
    asleep_ = true;
    version_++;
  }
}

// ---- Ring ----

bool Feel::render(uint32_t now, uint8_t brightness, bool pullShown, Rgb* px) const {
  if (state_ == FeelState::Off || asleep_ || count_ == 0) return false;
  if ((state_ == FeelState::Lobby || state_ == FeelState::Guess) && pullShown) return false;

  float lvl[N], white[N];
  Rgb col[N];
  for (uint8_t i = 0; i < N; i++) {
    col[i] = Rgb{0, 0, 0};
    lvl[i] = 0;
    white[i] = 0;
  }
  const uint32_t t = elapsed(now, stateMs_);
  const Rgb seerCol = seer_ >= 0 ? rouColor(players_[seer_].color) : Rgb{255, 255, 255};
  // Skala und Zeiger in Grundhelligkeit
  auto drawScale = [&](float base) {
    for (uint8_t k = 0; k < K; k++) {
      const uint8_t led = scaleLed(k);
      col[led] = mix(LEFT, RIGHT, (float)k / (K - 1));
      lvl[led] = base;
    }
  };
  auto drawPointer = [&](float strength) {
    for (uint8_t k = 0; k < K; k++) {
      const float w = pointerW(k, pos_);
      if (w <= 0) continue;
      const uint8_t led = scaleLed(k);
      lvl[led] = lvl[led] > w ? lvl[led] : w;
      white[led] = strength * w;
    }
  };
  auto drawGap = [&](Rgb c, float l) {
    for (uint8_t g = 0; g < 3; g++) {
      col[GAP[g]] = c;
      lvl[GAP[g]] = l;
    }
  };
  auto drawZones = [&](uint8_t upTo, float l) {  // Zonen 2 … upTo
    for (uint8_t k = 0; k < K; k++) {
      const float d = fabsf(posOf(k) - (float)target_);
      const uint8_t z = zoneOf(d);
      if (z < 2 || z > upTo) continue;
      const uint8_t led = scaleLed(k);
      col[led] = zoneColor(z);
      lvl[led] = l;
      white[led] = z == 4 ? 0.25f * l : 0.0f;
    }
  };

  if (state_ == FeelState::Lobby) {
    const int fl = findById(flashId_);
    const uint32_t ft = elapsed(now, flashMs_);
    for (uint8_t i = 0; i < N; i++) {
      col[i] = rouColor(players_[ownerOf(i)].color);
      lvl[i] = 0.28f;
      if (fl >= 0 && ft < JOIN_FX_MS && ownerOf(i) == fl) {
        const bool on = (ft / 250) % 2 == 0;
        lvl[i] = on ? 1.0f : 0.12f;
        white[i] = on ? 0.45f : 0.0f;
      }
    }
  } else if (state_ == FeelState::Guess) {
    drawScale(0.22f);
    drawPointer(0.85f);
    drawGap(seerCol, 0.25f + 0.5f * breath(now, 1800));
  } else if (state_ == FeelState::Locked && !readySeen_) {
    // Team-Modus: das andere Team überlegt links oder rechts
    drawScale(0.1f);
    drawPointer(1.0f);
    const Rgb other = TEAM[1 - seerTeam()];
    drawGap(other, (now / 400) % 2 ? 0.8f : 0.2f);
  } else if (state_ == FeelState::Locked) {
    // Trommelwirbel: ein Lichtpunkt pendelt immer schneller über die Skala, der Zeiger pulsiert
    drawScale(0.1f);
    const float sec = (float)elapsed(now, readyMs_) / 1000.0f;
    const float k = sec * 1000.0f / (float)app::FEEL_AUTO_MS;
    const float phase = sec * 0.6f + k * k * 2.2f;  // Pendelzyklen
    const float tri = fabsf(fmodf(phase, 2.0f) - 1.0f);  // 1 … 0 … 1
    const float head = (1.0f - tri) * (K - 1);
    for (uint8_t q = 0; q < K; q++) {
      const float d = fabsf((float)q - head);
      if (d < 2.0f) {
        const uint8_t led = scaleLed(q);
        white[led] = 0.5f * (1.0f - d / 2.0f);
        lvl[led] = lvl[led] > 0.5f ? lvl[led] : 0.5f;
      }
    }
    const float pulse = (elapsed(now, readyMs_) / (uint32_t)(220 - 140 * (k > 1 ? 1 : k))) % 2 ? 0.55f : 1.0f;
    drawPointer(pulse);
    drawGap(seerCol, 0.6f);
  } else if (state_ == FeelState::Reveal) {
    const uint32_t zoneAt = app::FEEL_LEAD_MS, finaleAt = app::FEEL_LEAD_MS + 3 * app::FEEL_ZONE_STEP_MS;
    if (t < zoneAt) {
      const float f = 1.0f - (float)t / zoneAt;
      drawScale(0.22f * f * f);
      drawPointer(1.0f);
    } else if (t < finaleAt) {
      const uint8_t stage = (uint8_t)((t - zoneAt) / app::FEEL_ZONE_STEP_MS);  // 0, 1, 2
      drawZones((uint8_t)(2 + stage), 0.85f);
      drawPointer(1.0f);
    } else {
      const uint32_t ft = t - finaleAt;
      if (points_ == 4) {
        // Volltreffer: Regenbogen rast um den ganzen Ring
        for (uint8_t i = 0; i < N; i++) {
          col[i] = wheel((uint8_t)(i * 256 / N + ft * 256 / 700));
          lvl[i] = 1.0f;
        }
      } else if (points_ > 0) {
        drawZones(4, 0.6f);
        if ((ft / 220) % 2 == 0) drawPointer(1.0f);
      } else {
        drawZones(4, 0.35f);
        if ((ft / 220) % 2 == 0) {
          for (uint8_t k = 0; k < K; k++) {
            const float w = pointerW(k, pos_);
            if (w <= 0) continue;
            const uint8_t led = scaleLed(k);
            col[led] = MISS;
            lvl[led] = w;
          }
        }
      }
    }
  } else if (state_ == FeelState::Result) {
    drawZones(4, 0.5f);
    drawPointer(0.4f + 0.5f * breath(t, 2000));
    // Lücke: so viele LEDs wie Punkte über 1 (4 → 3 LEDs), daneben eine rote
    if (points_ == 0) {
      col[GAP[1]] = MISS;
      lvl[GAP[1]] = 0.6f;
    } else {
      for (uint8_t g = 0; g < points_ - 1 && g < 3; g++) {
        col[GAP[g]] = GOLD;
        lvl[GAP[g]] = 0.7f;
      }
    }
  } else {  // Over
    const float b = 0.45f + 0.55f * breath(t, 2400);
    if (settings_.teams) {
      const uint32_t sum = (uint32_t)score_[0] + score_[1];
      const uint8_t split = sum ? (uint8_t)(((uint32_t)score_[0] * K + sum / 2) / sum) : K / 2;
      const int win = score_[0] == score_[1] ? -1 : score_[0] > score_[1] ? 0 : 1;
      for (uint8_t k = 0; k < K; k++) {
        const uint8_t tm = k < split ? 0 : 1;
        const uint8_t led = scaleLed(k);
        col[led] = TEAM[tm];
        lvl[led] = win < 0 || win == tm ? b : 0.15f;
      }
    } else {
      const uint8_t fill = maxScore() ? (uint8_t)(((uint32_t)score_[0] * K + maxScore() / 2) / maxScore()) : 0;
      for (uint8_t k = 0; k < K; k++) {
        const uint8_t led = scaleLed(k);
        if (newBest_) {
          col[led] = wheel((uint8_t)(k * 256 / K + t * 256 / 2400));
          lvl[led] = k < fill ? 1.0f : 0.12f;
        } else {
          col[led] = GOLD;
          lvl[led] = k < fill ? b : 0.06f;
        }
      }
    }
    drawGap(GOLD, 0.3f);
  }

  uint32_t sum = 0;
  for (uint8_t i = 0; i < N; i++) {
    const float l = clamp01(lvl[i]), wh = clamp01(white[i]) * 255.0f;
    const float r = col[i].r * l + wh, g = col[i].g * l + wh, bl = col[i].b * l + wh;
    const Rgb full = {(uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(bl > 255 ? 255 : bl)};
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

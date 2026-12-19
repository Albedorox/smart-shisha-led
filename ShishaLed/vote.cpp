#include "vote.h"

#include <math.h>
#include <string.h>

#include "roulette.h"  // rouColor: gleiche Spielerfarben wie beim Roulette
#include "time_util.h"
#include "utf8_util.h"

namespace {

constexpr uint8_t N = (uint8_t)app::LED_COUNT;
static_assert(app::LED_COUNT / app::VOTE_MAX_PLAYERS >= 2, "jedes Segment braucht mindestens 2 LEDs");
static_assert(app::VOTE_MAX_PLAYERS <= app::ROU_MAX_PLAYERS, "Farben kommen aus der Roulette-Palette");
static_assert(app::VOTE_MAX_PLAYERS <= 127, "Stimme passt in int8_t");

// Vergabereihenfolge wie beim Roulette: Nachbarsegmente unterscheiden sich deutlich
constexpr uint8_t COLOR_ORDER[8] = {0, 5, 3, 2, 6, 4, 1, 7};

constexpr uint32_t JOIN_FX_MS = 1500;
constexpr uint32_t BREATH_MS = 2400;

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

}  // namespace

Vote::Vote() = default;

void Vote::seed(uint32_t s) {
  rng_ = s ^ 0x1B873593u;
  if (!rng_) rng_ = 1;
}

uint32_t Vote::next32() {
  uint32_t x = rng_;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rng_ = x;
  return x;
}

// ---- Hilfen ----

void Vote::touch(uint32_t now) {
  lastAction_ = now;
  if (asleep_) {
    asleep_ = false;
    version_++;
  }
}

void Vote::setState(uint32_t now, VoteState s) {
  state_ = s;
  stateMs_ = now;
  version_++;
}

void Vote::startGame() {
  state_ = VoteState::Lobby;
  asleep_ = false;
  round_ = 0;
  q_ = 0;
  histStart_ = histLen_ = 0;
  unanimous_ = 0;
  orderLen_ = top_ = 0;
}

uint8_t Vote::freeColor() const {
  for (uint8_t k = 0; k < 8; k++) {
    const uint8_t c = COLOR_ORDER[k];
    bool used = false;
    for (uint8_t i = 0; i < count_; i++) used = used || players_[i].color == c;
    if (!used) return c;
  }
  return 0;
}

int Vote::findById(const char* id) const {
  if (!id) return -1;
  for (uint8_t i = 0; i < count_; i++) {
    if (!strcmp(players_[i].id, id)) return i;
  }
  return -1;
}

int Vote::findByUid(uint8_t uid) const {
  if (!uid) return -1;
  for (uint8_t i = 0; i < count_; i++) {
    if (players_[i].uid == uid) return i;
  }
  return -1;
}

uint8_t Vote::voters() const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < count_; i++) n += players_[i].guest ? 0 : 1;
  return n;
}

uint8_t Vote::votesCast() const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < count_; i++) n += players_[i].vote >= 0 ? 1 : 0;
  return n;
}

bool Vote::allIn() const {
  if (state_ != VoteState::Voting) return false;
  const uint8_t v = voters();
  return v >= app::VOTE_MIN_VOTERS && votesCast() == v;
}

uint32_t Vote::autoInMs(uint32_t now) const {
  if (!allInSeen_ || state_ != VoteState::Voting) return 0;
  const uint32_t t = elapsed(now, allInMs_);
  return t < app::VOTE_AUTO_MS ? app::VOTE_AUTO_MS - t : 1;
}

void Vote::segment(uint8_t i, uint8_t* first, uint8_t* count) const {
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

uint8_t Vote::ownerOf(uint8_t led) const {
  uint8_t i = 0;
  while (i + 1 < count_ && (uint32_t)(i + 1) * N / count_ <= led) i++;
  return i;
}

void Vote::block(uint8_t i, uint8_t* first, uint8_t* count) const {
  uint32_t before = 0;
  for (uint8_t k = 0; k < i && k < count_; k++) before += tally_[k];
  const uint32_t total = orderLen_ ? orderLen_ : 1;
  const uint8_t a = (uint8_t)(before * N / total);
  const uint8_t b = (uint8_t)((before + (i < count_ ? tally_[i] : 0)) * N / total);
  *first = a;
  *count = (uint8_t)(b - a);
}

void Vote::clearVotes() {
  for (uint8_t i = 0; i < count_; i++) players_[i].vote = -1;
  allInSeen_ = false;
}

uint32_t Vote::revealMs() const {
  return app::VOTE_LEAD_MS + (uint32_t)orderLen_ * app::VOTE_STEP_MS + app::VOTE_FINALE_MS;
}

uint32_t Vote::stateElapsed(uint32_t now) const { return state_ == VoteState::Off ? 0 : elapsed(now, stateMs_); }

uint32_t Vote::sleepInMs(uint32_t now) const {
  if (state_ == VoteState::Off || asleep_) return 0;
  const uint32_t t = elapsed(now, lastAction_);
  return t < app::VOTE_SLEEP_MS ? app::VOTE_SLEEP_MS - t : 0;
}

const VoteRound& Vote::history(uint8_t i) const {
  return hist_[(histStart_ + i) % app::VOTE_HISTORY];
}

// ---- Spieler ----

VoteErr Vote::join(uint32_t now, const char* id, size_t idLen, const char* name, size_t nameLen, bool guest,
                   int32_t color) {
  if (!validId(id, idLen)) return VoteErr::InvalidId;
  if (color < -1 || color >= (int32_t)app::VOTE_MAX_PLAYERS) return VoteErr::OutOfRange;
  char nm[app::NAME_BUF];
  if (utf8::normalizeName(name, nameLen, app::NAME_MAX_CODEPOINTS, "", nm, sizeof(nm)) != utf8::NameResult::Ok) {
    return VoteErr::InvalidName;
  }
  char idz[app::ROU_ID_LEN + 1];
  memcpy(idz, id, app::ROU_ID_LEN);
  idz[app::ROU_ID_LEN] = '\0';
  const int self = findById(idz);
  for (uint8_t i = 0; i < count_; i++) {
    if ((int)i == self) continue;
    if (sameName(players_[i].name, nm)) return VoteErr::NameTaken;
    if (color >= 0 && players_[i].color == color) return VoteErr::ColorTaken;
  }

  if (self >= 0) {
    VotePlayer& p = players_[self];
    copyStr(p.name, nm, sizeof(p.name));
    if (color >= 0) p.color = (uint8_t)color;
  } else {
    // Neue Spieler verschieben die Blöcke; während der Auflösung stünden sie dann falsch.
    if (state_ == VoteState::Reveal) return VoteErr::Busy;
    if (count_ >= app::VOTE_MAX_PLAYERS) return VoteErr::Full;
    if (state_ == VoteState::Off) startGame();
    if (state_ == VoteState::Result) {  // Ergebnis passt nicht mehr zu den Segmenten
      orderLen_ = top_ = 0;
      for (uint8_t i = 0; i < count_; i++) tally_[i] = 0;
    }
    // uid: fortlaufend, nie 0 und nie doppelt
    uint8_t uid = nextUid_;
    do {
      uid = (uint8_t)(uid + 1);
    } while (uid == 0 || findByUid(uid) >= 0);
    nextUid_ = uid;
    VotePlayer& p = players_[count_];
    p = VotePlayer();
    copyStr(p.id, idz, sizeof(p.id));
    p.uid = uid;
    copyStr(p.name, nm, sizeof(p.name));
    p.color = color >= 0 ? (uint8_t)color : freeColor();
    p.guest = guest;
    tally_[count_] = 0;
    count_++;
    copyStr(flashId_, idz, sizeof(flashId_));
    flashMs_ = now;
  }
  touch(now);
  version_++;
  return VoteErr::None;
}

VoteErr Vote::remove(uint32_t now, uint8_t uid) {
  const int idx = findByUid(uid);
  if (idx < 0) return VoteErr::None;
  if (state_ == VoteState::Reveal) return VoteErr::Busy;
  const uint8_t r = (uint8_t)idx;
  // Stimmen für die Person verfallen (die Wähler stimmen neu ab), spätere Indizes rücken auf
  for (uint8_t i = 0; i < count_; i++) {
    VotePlayer& p = players_[i];
    if (p.vote == (int8_t)r) p.vote = -1;
    else if (p.vote > (int8_t)r) p.vote--;
  }
  // Ergebnis der Runde mitziehen: Stimmen für die Person fallen aus der Anzeige
  uint8_t k = 0;
  for (uint8_t j = 0; j < orderLen_; j++) {
    if (order_[j] == r) continue;
    order_[k++] = order_[j] > r ? (uint8_t)(order_[j] - 1) : order_[j];
  }
  orderLen_ = k;
  for (uint8_t i = r; i + 1 < count_; i++) {
    players_[i] = players_[i + 1];
    tally_[i] = tally_[i + 1];
  }
  count_--;
  players_[count_] = VotePlayer();
  tally_[count_] = 0;
  top_ = 0;
  for (uint8_t i = 0; i < count_; i++) top_ = tally_[i] > top_ ? tally_[i] : top_;
  if (count_ == 0) {
    state_ = VoteState::Off;
    asleep_ = false;
  } else if (state_ == VoteState::Result && orderLen_ == 0) {
    setState(now, VoteState::Lobby);
  }
  touch(now);
  version_++;
  return VoteErr::None;
}

void Vote::end() {
  for (uint8_t i = 0; i < count_; i++) players_[i] = VotePlayer();
  count_ = 0;
  state_ = VoteState::Off;
  asleep_ = false;
  allInSeen_ = false;
  orderLen_ = top_ = 0;
  histStart_ = histLen_ = 0;
  flashId_[0] = '\0';
  version_++;
}

// ---- Runde ----

VoteErr Vote::next(uint32_t now, uint32_t round, uint16_t q) {
  if (state_ == VoteState::Reveal) return VoteErr::Busy;
  if (state_ == VoteState::Off || count_ < app::VOTE_MIN_PLAYERS || voters() < app::VOTE_MIN_VOTERS) {
    return VoteErr::TooFew;
  }
  if (round != round_) return VoteErr::Stale;
  if (q > app::VOTE_Q_MAX) return VoteErr::InvalidQuestion;
  touch(now);
  round_++;
  q_ = q;
  clearVotes();
  orderLen_ = top_ = 0;
  for (uint8_t i = 0; i < count_; i++) tally_[i] = 0;
  setState(now, VoteState::Voting);
  return VoteErr::None;
}

VoteErr Vote::vote(uint32_t now, const char* id, size_t idLen, uint8_t forUid, uint32_t round) {
  if (!validId(id, idLen)) return VoteErr::InvalidId;
  if (round != round_) return VoteErr::Stale;
  if (state_ == VoteState::Reveal || state_ == VoteState::Result) return VoteErr::Stale;
  if (state_ != VoteState::Voting) return VoteErr::NotVoting;
  char idz[app::ROU_ID_LEN + 1];
  memcpy(idz, id, app::ROU_ID_LEN);
  idz[app::ROU_ID_LEN] = '\0';
  const int me = findById(idz);
  if (me < 0) return VoteErr::NotPlayer;
  if (players_[me].guest) return VoteErr::Guest;
  const int target = findByUid(forUid);
  if (target < 0) return VoteErr::OutOfRange;
  touch(now);
  players_[me].vote = (int8_t)target;
  if (allIn() && !allInSeen_) {
    allInSeen_ = true;
    allInMs_ = now;
  }
  version_++;
  return VoteErr::None;
}

VoteErr Vote::reveal(uint32_t now, uint32_t round, VoteBy by) {
  if (round != round_ || state_ == VoteState::Reveal || state_ == VoteState::Result) return VoteErr::Stale;
  if (state_ != VoteState::Voting) return VoteErr::NotVoting;
  if (votesCast() < app::VOTE_MIN_VOTERS) return VoteErr::FewVotes;
  touch(now);
  rng_ ^= now * 2654435761u;
  if (!rng_) rng_ = 1;

  for (uint8_t i = 0; i < count_; i++) tally_[i] = 0;
  orderLen_ = 0;
  for (uint8_t i = 0; i < count_; i++) {
    const int8_t v = players_[i].vote;
    if (v < 0) continue;
    tally_[v]++;
    order_[orderLen_++] = (uint8_t)v;
  }
  // Reihenfolge der Auflösung mischen: verrät nicht, wer wen gewählt hat, und macht es spannend
  for (uint8_t i = orderLen_; i > 1; i--) {
    const uint8_t j = (uint8_t)(next32() % i);
    const uint8_t t = order_[i - 1];
    order_[i - 1] = order_[j];
    order_[j] = t;
  }
  score();
  by_ = by;
  allInSeen_ = false;
  setState(now, VoteState::Reveal);
  return VoteErr::None;
}

void Vote::score() {
  top_ = 0;
  for (uint8_t i = 0; i < count_; i++) top_ = tally_[i] > top_ ? tally_[i] : top_;
  VoteRound r;
  r.q = q_;
  r.votes = orderLen_;
  r.top = top_;
  uint8_t w = 0;
  for (uint8_t i = 0; i < count_; i++) {
    VotePlayer& p = players_[i];
    if (isWinner(i)) {
      if (p.wins < 0xFFFF) p.wins++;
      if (w < 3) r.win[w++] = p.uid;
    }
    if (p.vote < 0) continue;  // nicht abgestimmt: Serie bleibt, wie sie ist
    if (isWinner((uint8_t)p.vote)) {
      if (p.sense < 0xFFFF) p.sense++;
      if (p.streak < 255) p.streak++;
      if (p.streak > p.best) p.best = p.streak;
    } else {
      p.streak = 0;
    }
  }
  if (unanimous() && unanimous_ < 0xFFFF) unanimous_++;
  if (histLen_ < app::VOTE_HISTORY) {
    hist_[(histStart_ + histLen_) % app::VOTE_HISTORY] = r;
    histLen_++;
  } else {
    hist_[histStart_] = r;
    histStart_ = (uint8_t)((histStart_ + 1) % app::VOTE_HISTORY);
  }
}

bool Vote::onPullStarted(uint32_t now) {
  if (state_ != VoteState::Voting || asleep_ || !settings_.pullReveal || !allIn()) return false;
  return reveal(now, round_, VoteBy::Pull) == VoteErr::None;
}

void Vote::wake(uint32_t now) { touch(now); }

VoteErr Vote::applySettings(uint32_t now, const VoteSettingsPatch& p) {
  if (!(p.hasPullReveal || p.hasOpen || p.hasCats)) return VoteErr::EmptyPatch;
  if (p.hasCats && (p.cats < 1 || p.cats > 0xFFFF)) return VoteErr::OutOfRange;
  if (p.hasPullReveal) settings_.pullReveal = p.pullReveal;
  if (p.hasOpen) settings_.open = p.open;
  if (p.hasCats) settings_.cats = (uint16_t)p.cats;
  touch(now);
  version_++;
  return VoteErr::None;
}

VoteErr Vote::addQuestion(uint32_t now, const char* text, size_t len, uint16_t* newId) {
  char buf[app::VOTE_Q_BUF];
  if (utf8::normalizeName(text, len, app::VOTE_Q_MAX_CODEPOINTS, "", buf, sizeof(buf)) != utf8::NameResult::Ok) {
    return VoteErr::InvalidQuestion;
  }
  size_t cps = 0;
  utf8::validate(buf, strlen(buf), &cps);
  if (cps < app::VOTE_Q_MIN_CODEPOINTS) return VoteErr::InvalidQuestion;
  if (qCount_ >= app::VOTE_MAX_QUESTIONS) return VoteErr::QuestionsFull;
  // id 1 … 999, keine doppelt (Fragennummer = VOTE_OWN_BASE + id)
  uint16_t id = nextQId_;
  bool used;
  do {
    id = (uint16_t)(id % (app::VOTE_Q_MAX - app::VOTE_OWN_BASE) + 1);
    used = false;
    for (uint8_t i = 0; i < qCount_; i++) used = used || questions_[i].id == id;
  } while (used);
  nextQId_ = id;
  VoteQuestion& q = questions_[qCount_++];
  q.id = id;
  copyStr(q.text, buf, sizeof(q.text));
  if (newId) *newId = id;
  touch(now);
  qVersion_++;
  version_++;
  return VoteErr::None;
}

void Vote::removeQuestion(uint32_t now, uint16_t id) {
  for (uint8_t i = 0; i < qCount_; i++) {
    if (questions_[i].id != id) continue;
    for (uint8_t k = i; k + 1 < qCount_; k++) questions_[k] = questions_[k + 1];
    qCount_--;
    questions_[qCount_] = VoteQuestion();
    touch(now);
    qVersion_++;
    version_++;
    return;
  }
}

void Vote::tick(uint32_t now) {
  if (state_ == VoteState::Voting) {
    const bool in = allIn();
    if (in && !allInSeen_) {  // z. B. jemand ohne Stimme hat die Runde verlassen
      allInSeen_ = true;
      allInMs_ = now;
      version_++;
    } else if (!in && allInSeen_) {  // jemand Neues ist dazugekommen
      allInSeen_ = false;
      version_++;
    }
    if (allInSeen_ && !asleep_ && elapsed(now, allInMs_) >= app::VOTE_AUTO_MS) reveal(now, round_, VoteBy::Auto);
  }
  if (state_ == VoteState::Reveal && elapsed(now, stateMs_) >= revealMs()) setState(now, VoteState::Result);
  if (state_ != VoteState::Off && state_ != VoteState::Reveal && !asleep_ &&
      elapsed(now, lastAction_) >= app::VOTE_SLEEP_MS) {
    asleep_ = true;
    version_++;
  }
}

// ---- Ring ----

bool Vote::render(uint32_t now, uint8_t brightness, bool pullShown, Rgb* px) const {
  if (state_ == VoteState::Off || asleep_ || count_ == 0) return false;
  const bool waiting = state_ == VoteState::Lobby || (state_ == VoteState::Voting && !allInSeen_);
  if (waiting && pullShown) return false;

  float lvl[N], white[N];
  Rgb col[N];
  for (uint8_t i = 0; i < N; i++) {
    col[i] = rouColor(players_[ownerOf(i)].color);
    lvl[i] = 0;
    white[i] = 0;
  }
  const uint32_t t = elapsed(now, stateMs_);
  const int fl = findById(flashId_);
  const uint32_t ft = elapsed(now, flashMs_);

  if (state_ == VoteState::Lobby || (state_ == VoteState::Voting && !allInSeen_)) {
    // Lobby: ruhige Segmente. Abstimmen: wer gestimmt hat, leuchtet; wer noch fehlt, atmet schwach.
    const float b = breath(now, 1600);
    for (uint8_t i = 0; i < N; i++) {
      const VotePlayer& p = players_[ownerOf(i)];
      if (state_ == VoteState::Lobby) lvl[i] = 0.28f;
      else if (p.guest) lvl[i] = 0.18f;
      else if (p.vote >= 0) { lvl[i] = 0.9f; white[i] = 0.12f; }
      else lvl[i] = 0.06f + 0.24f * b;
      if (fl >= 0 && ft < JOIN_FX_MS && ownerOf(i) == fl) {
        const bool on = (ft / 250) % 2 == 0;
        lvl[i] = on ? 1.0f : 0.12f;
        white[i] = on ? 0.45f : 0.0f;
      }
    }
  } else if (state_ == VoteState::Voting) {
    // Alle haben abgestimmt: Trommelwirbel, ein weißer Lichtpunkt wird immer schneller
    const float sec = (float)elapsed(now, allInMs_) / 1000.0f;
    const float k = sec * 1000.0f / (float)app::VOTE_AUTO_MS;
    const float pos = fmodf((sec * 1.2f + k * k * 3.0f) * N, (float)N);
    for (uint8_t i = 0; i < N; i++) {
      float d = fabsf((float)i - pos);
      if (d > N / 2.0f) d = N - d;
      const float head = d < 2.5f ? 1.0f - d / 2.5f : 0.0f;
      lvl[i] = 0.45f + 0.55f * head;
      white[i] = 0.6f * head;
    }
  } else {
    // Auflösung und Ergebnis: Blöcke nach Stimmenanteil
    const uint32_t steps = state_ == VoteState::Result ? orderLen_
                           : t < app::VOTE_LEAD_MS ? 0
                           : (t - app::VOTE_LEAD_MS) / app::VOTE_STEP_MS + 1;
    const uint8_t arrived = (uint8_t)(steps < orderLen_ ? steps : orderLen_);
    const uint32_t lastAt = app::VOTE_LEAD_MS + (arrived ? (uint32_t)(arrived - 1) * app::VOTE_STEP_MS : 0);
    const uint32_t finaleAt = app::VOTE_LEAD_MS + (uint32_t)orderLen_ * app::VOTE_STEP_MS;
    const bool finale = state_ == VoteState::Result || t >= finaleAt;
    uint8_t recv[app::VOTE_MAX_PLAYERS] = {};
    for (uint8_t j = 0; j < arrived; j++) recv[order_[j]]++;
    const int newest = arrived ? order_[arrived - 1] : -1;
    for (uint8_t i = 0; i < N; i++) col[i] = Rgb{0, 0, 0};
    for (uint8_t c = 0; c < count_; c++) {
      if (!tally_[c]) continue;
      uint8_t first, cnt;
      block(c, &first, &cnt);
      const uint8_t filled = (uint8_t)((uint32_t)cnt * recv[c] / tally_[c]);
      const uint8_t before = recv[c] ? (uint8_t)((uint32_t)cnt * (recv[c] - 1) / tally_[c]) : 0;
      const Rgb cc = rouColor(players_[c].color);
      for (uint8_t k = 0; k < cnt; k++) {
        const uint8_t led = (uint8_t)((first + k) % N);
        col[led] = cc;
        if (state_ == VoteState::Result) {
          const uint32_t rt = elapsed(now, stateMs_);
          if (unanimous()) {
            // Einstimmig: ganzer Ring, ein heller Schein läuft herum
            const float g = (float)(rt % 1800) * N / 1800.0f;
            float d = fabsf((float)led - g);
            if (d > N / 2.0f) d = N - d;
            lvl[led] = 0.55f + 0.45f * breath(rt, BREATH_MS);
            white[led] = d < 2.0f ? 0.5f * (1.0f - d / 2.0f) : 0.0f;
          } else {
            lvl[led] = isWinner(c) ? 0.45f + 0.55f * breath(rt, BREATH_MS) : 0.1f;
          }
        } else if (finale) {
          const bool on = (t - finaleAt) % 400 < 250;
          lvl[led] = isWinner(c) ? (on ? 1.0f : 0.15f) : 0.15f;
          white[led] = isWinner(c) && on ? 0.3f : 0.0f;
        } else if (t < app::VOTE_LEAD_MS) {
          lvl[led] = 0;  // Spannung: Ring dunkel
        } else if (k < filled) {
          lvl[led] = 0.85f;
          const bool fresh = (int)c == newest && k >= before && t - lastAt < 300;
          white[led] = fresh ? 0.6f * (1.0f - (float)(t - lastAt) / 300.0f) : 0.0f;
        }
      }
    }
    if (state_ == VoteState::Reveal && t < app::VOTE_LEAD_MS) {
      // Übergang: die Segmente der Abstimmung verlöschen
      const float f = 1.0f - (float)t / app::VOTE_LEAD_MS;
      for (uint8_t i = 0; i < N; i++) {
        col[i] = rouColor(players_[ownerOf(i)].color);
        lvl[i] = 0.5f * f * f;
      }
    }
  }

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

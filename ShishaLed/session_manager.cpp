#include "session_manager.h"

#include <string.h>

namespace {

void copyName(char* dst, const char* src) {
  strncpy(dst, src, app::NAME_BUF - 1);
  dst[app::NAME_BUF - 1] = '\0';
}

}  // namespace

SessionManager::SessionManager() {
  copyName(currentName_, app::DEFAULT_NAME);
  copyName(pullName_, app::DEFAULT_NAME);
}

utf8::NameResult SessionManager::setName(const char* utf8Name, size_t len) {
  return utf8::normalizeName(utf8Name, len, app::NAME_MAX_CODEPOINTS, app::DEFAULT_NAME, currentName_,
                             sizeof(currentName_));
}

void SessionManager::onPullStarted(uint32_t seq) {
  copyName(pullName_, currentName_);
  pullSeq_ = seq;
  hasPullName_ = true;
}

void SessionManager::onPullCompleted(const PullRecord& rec, bool diagnostic) {
  LeaderboardEntry e;
  copyName(e.name, hasPullName_ && pullSeq_ == rec.seq ? pullName_ : currentName_);
  e.durationMs = rec.durationMs;
  e.endedAtMs = rec.endedAtMs;
  e.seq = rec.seq;
  e.truncated = rec.truncated;
  e.diagnostic = diagnostic;

  lastPull_ = e;
  hasLastPull_ = true;
  lastRecord_ = false;
  if (diagnostic) return;  // SEN-10: weder Rangliste noch Zähler

  pullCount_++;
  totalMs_ += e.durationMs;
  insert(e);
  lastRecord_ = entryCount_ >= 2 && entries_[0].seq == e.seq;
  recent_[recentPos_] = e;
  recentPos_ = (recentPos_ + 1) % app::RECENT_SIZE;
  if (recentCount_ < app::RECENT_SIZE) recentCount_++;
  lbVersion_++;
}

const LeaderboardEntry& SessionManager::recent(uint8_t i) const {
  const uint8_t oldest = (uint8_t)((recentPos_ + app::RECENT_SIZE - recentCount_) % app::RECENT_SIZE);
  return recent_[(oldest + i) % app::RECENT_SIZE];
}

void SessionManager::insert(const LeaderboardEntry& e) {
  // Absteigend nach Dauer; bei Gleichstand bleibt der früher beendete Zug vorn (SES-02).
  uint8_t pos = 0;
  while (pos < entryCount_ && entries_[pos].durationMs >= e.durationMs) pos++;
  if (pos >= app::LEADERBOARD_SIZE) return;
  const uint8_t last = entryCount_ < app::LEADERBOARD_SIZE ? entryCount_ : app::LEADERBOARD_SIZE - 1;
  for (uint8_t i = last; i > pos; i--) entries_[i] = entries_[i - 1];
  entries_[pos] = e;
  if (entryCount_ < app::LEADERBOARD_SIZE) entryCount_++;
}

void SessionManager::resetLeaderboard() {
  entryCount_ = 0;
  pullCount_ = 0;
  recentCount_ = 0;
  recentPos_ = 0;
  totalMs_ = 0;
  lastRecord_ = false;
  lbVersion_++;
}

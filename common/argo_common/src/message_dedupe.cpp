#include "message_dedupe.h"

bool MessageDedupe::isDuplicate(const char* mid) {
  if (!mid || !mid[0]) return false;
  for (size_t i = 0; i < kDedupeCacheSize; ++i) {
    if (cache_[i].length() > 0 && cache_[i] == mid) {
      ++duplicate_count;
      return true;
    }
  }
  return false;
}

void MessageDedupe::remember(const char* mid) {
  if (!mid || !mid[0]) return;
  cache_[idx_] = mid;
  idx_ = (idx_ + 1) % kDedupeCacheSize;
}

void MessageDedupe::reset() {
  duplicate_count = 0;
  idx_ = 0;
  for (size_t i = 0; i < kDedupeCacheSize; ++i) cache_[i] = "";
}

#pragma once

#include <Arduino.h>

#include "protocol_constants.h"

class MessageDedupe {
 public:
  uint32_t duplicate_count = 0;

  bool isDuplicate(const char* mid);
  void remember(const char* mid);
  void reset();

 private:
  String cache_[kDedupeCacheSize];
  size_t idx_ = 0;
};

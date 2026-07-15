#include "link_types.h"

#include <cstring>

const char* linkPolicyModeToString(const LinkPolicyMode mode) {
  switch (mode) {
    case LinkPolicyMode::AUTO:
      return "AUTO";
    case LinkPolicyMode::MANUAL:
      return "MANUAL";
    case LinkPolicyMode::DUAL_SAFE:
      return "DUAL_SAFE";
    case LinkPolicyMode::FAILOVER:
      return "FAILOVER";
    case LinkPolicyMode::BROADCAST_ALL_SAFE:
      return "BROADCAST_ALL_SAFE";
  }
  return "AUTO";
}

LinkPolicyMode linkPolicyModeFromString(const char* s) {
  if (!s || !s[0]) return LinkPolicyMode::AUTO;
  if (strcasecmp(s, "MANUAL") == 0) return LinkPolicyMode::MANUAL;
  if (strcasecmp(s, "DUAL_SAFE") == 0) return LinkPolicyMode::DUAL_SAFE;
  if (strcasecmp(s, "FAILOVER") == 0) return LinkPolicyMode::FAILOVER;
  if (strcasecmp(s, "BROADCAST_ALL_SAFE") == 0) return LinkPolicyMode::BROADCAST_ALL_SAFE;
  return LinkPolicyMode::AUTO;
}

bool linkPolicyModeImplemented(const LinkPolicyMode mode) {
  return mode == LinkPolicyMode::AUTO || mode == LinkPolicyMode::MANUAL;
}

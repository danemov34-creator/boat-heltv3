#pragma once

#include <Arduino.h>
#include <stdint.h>

// ELRS-inspired telemetry budgeting for Commander→TX LoRa.
// Control / link replies always win; unsolicited sensor TLM only on ratio slots.
//
// Ratio semantics (same idea as ExpressLRS TlmDenom):
//   off  → no unsolicited sensor telemetry (NO_TLM)
//   1:N  → one TLM packet every N link slots
//   std  → 1:8 when M19 loopback is compiled in, else 1:4
//
// Link slot clock is Commander-local (craft-side analogue of OTA nonce).
// veh_hb remains independent (link presence, like CRSF link stats).

enum class TlmRatioId : uint8_t {
  Off = 0,
  OneTo2 = 1,
  OneTo4 = 2,
  OneTo8 = 3,
  OneTo16 = 4,
  OneTo32 = 5,
  OneTo64 = 6,
  Std = 7,
};

// Virtual link slot period. With min LoRa spacing ~120 ms, 250 ms keeps TLM
// from saturating half-duplex while still allowing useful HUD rates at 1:2/1:4.
static constexpr unsigned long kTlmLinkSlotMs = 250;

inline uint8_t tlmRatioDenomFor(const TlmRatioId id, const bool m19_loopback) {
  switch (id) {
    case TlmRatioId::Off:
      return 0;
    case TlmRatioId::OneTo2:
      return 2;
    case TlmRatioId::OneTo4:
      return 4;
    case TlmRatioId::OneTo8:
      return 8;
    case TlmRatioId::OneTo16:
      return 16;
    case TlmRatioId::OneTo32:
      return 32;
    case TlmRatioId::OneTo64:
      return 64;
    case TlmRatioId::Std:
    default:
      return m19_loopback ? 8 : 4;
  }
}

inline const char* tlmRatioIdToString(const TlmRatioId id) {
  switch (id) {
    case TlmRatioId::Off:
      return "off";
    case TlmRatioId::OneTo2:
      return "1:2";
    case TlmRatioId::OneTo4:
      return "1:4";
    case TlmRatioId::OneTo8:
      return "1:8";
    case TlmRatioId::OneTo16:
      return "1:16";
    case TlmRatioId::OneTo32:
      return "1:32";
    case TlmRatioId::OneTo64:
      return "1:64";
    case TlmRatioId::Std:
      return "std";
    default:
      return "std";
  }
}

inline bool tlmRatioIdFromString(const char* text, TlmRatioId* out) {
  if (!text || !out) return false;
  if (strcasecmp(text, "off") == 0 || strcasecmp(text, "no_tlm") == 0) {
    *out = TlmRatioId::Off;
    return true;
  }
  if (strcasecmp(text, "1:2") == 0 || strcasecmp(text, "2") == 0) {
    *out = TlmRatioId::OneTo2;
    return true;
  }
  if (strcasecmp(text, "1:4") == 0 || strcasecmp(text, "4") == 0) {
    *out = TlmRatioId::OneTo4;
    return true;
  }
  if (strcasecmp(text, "1:8") == 0 || strcasecmp(text, "8") == 0) {
    *out = TlmRatioId::OneTo8;
    return true;
  }
  if (strcasecmp(text, "1:16") == 0 || strcasecmp(text, "16") == 0) {
    *out = TlmRatioId::OneTo16;
    return true;
  }
  if (strcasecmp(text, "1:32") == 0 || strcasecmp(text, "32") == 0) {
    *out = TlmRatioId::OneTo32;
    return true;
  }
  if (strcasecmp(text, "1:64") == 0 || strcasecmp(text, "64") == 0) {
    *out = TlmRatioId::OneTo64;
    return true;
  }
  if (strcasecmp(text, "std") == 0 || strcasecmp(text, "standard") == 0) {
    *out = TlmRatioId::Std;
    return true;
  }
  return false;
}

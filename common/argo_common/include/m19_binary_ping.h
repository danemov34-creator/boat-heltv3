#pragma once
// M19 R7 — ultra-short binary ping/pong on LoRa air (USB expands to JSONL).
// Layout (little-endian), total 12 bytes:
//  [0]    magic/version marker 0xB1 (packet type family)
//  [1]    type  0x01=ping 0x02=pong
//  [2..3] seq   uint16
//  [4]    status flags: bit0=physical_output_false bit1=echo bit2=retry
//  [5]    attempt / role flags uint8
//  [6..7] ack_tag uint16 (hash of USB mid) — also used as route/correlation id
//  [8..9] tr_tag  uint16 (short trace)
//  [10..11] ts_ms uint16 (mono ms truncated)
// Reject unknown magic (bad version).

#include <stddef.h>
#include <stdint.h>
#include <string.h>

static constexpr uint8_t kM19BinMagic = 0xB1;
static constexpr uint8_t kM19BinTypePing = 0x01;
static constexpr uint8_t kM19BinTypePong = 0x02;
static constexpr size_t kM19BinPacketLen = 12;
static constexpr uint8_t kM19BinFlagPoFalse = 0x01;
static constexpr uint8_t kM19BinFlagEcho = 0x02;
static constexpr uint8_t kM19BinFlagRetry = 0x04;

inline uint16_t m19HashTag16(const char* s) {
  uint32_t h = 2166136261u;
  if (!s) return 0;
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p; ++p) {
    h ^= *p;
    h *= 16777619u;
  }
  return static_cast<uint16_t>(h ^ (h >> 16));
}

inline void m19PackBinPingPong(uint8_t* out, size_t out_len, uint8_t type, uint16_t seq,
                               uint8_t flags, uint8_t attempt, uint16_t ack_tag, uint16_t tr_tag,
                               uint16_t ts_ms) {
  if (!out || out_len < kM19BinPacketLen) return;
  out[0] = kM19BinMagic;
  out[1] = type;
  out[2] = static_cast<uint8_t>(seq & 0xFF);
  out[3] = static_cast<uint8_t>((seq >> 8) & 0xFF);
  out[4] = flags | kM19BinFlagPoFalse;
  out[5] = attempt;
  out[6] = static_cast<uint8_t>(ack_tag & 0xFF);
  out[7] = static_cast<uint8_t>((ack_tag >> 8) & 0xFF);
  out[8] = static_cast<uint8_t>(tr_tag & 0xFF);
  out[9] = static_cast<uint8_t>((tr_tag >> 8) & 0xFF);
  out[10] = static_cast<uint8_t>(ts_ms & 0xFF);
  out[11] = static_cast<uint8_t>((ts_ms >> 8) & 0xFF);
}

inline bool m19UnpackBinPingPong(const uint8_t* in, size_t len, uint8_t* type, uint16_t* seq,
                                 uint8_t* flags, uint8_t* attempt, uint16_t* ack_tag,
                                 uint16_t* tr_tag, uint16_t* ts_ms) {
  if (!in || len < kM19BinPacketLen || in[0] != kM19BinMagic) return false;
  if (type) *type = in[1];
  if (seq) *seq = static_cast<uint16_t>(in[2] | (static_cast<uint16_t>(in[3]) << 8));
  if (flags) *flags = in[4];
  if (attempt) *attempt = in[5];
  if (ack_tag) *ack_tag = static_cast<uint16_t>(in[6] | (static_cast<uint16_t>(in[7]) << 8));
  if (tr_tag) *tr_tag = static_cast<uint16_t>(in[8] | (static_cast<uint16_t>(in[9]) << 8));
  if (ts_ms) *ts_ms = static_cast<uint16_t>(in[10] | (static_cast<uint16_t>(in[11]) << 8));
  return true;
}

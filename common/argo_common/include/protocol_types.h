#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

inline const char* protocolGetType(const JsonDocument& doc) {
  if (doc["t"].is<const char*>()) return doc["t"];
  return doc["type"] | "";
}

inline bool protocolTypeIs(const JsonDocument& doc, const char* compact, const char* legacy) {
  const char* t = protocolGetType(doc);
  return strcmp(t, compact) == 0 || (legacy && strcmp(t, legacy) == 0);
}

inline const char* protocolTypeLabelRu(const char* t) {
  if (!t || !t[0]) return "неизвестно";
  if (strcmp(t, "tx_hb") == 0 || strcmp(t, "tx_heartbeat") == 0) return "heartbeat TX";
  if (strcmp(t, "veh_hb") == 0 || strcmp(t, "vehicle_heartbeat") == 0) return "heartbeat аппарата";
  if (strcmp(t, "ping") == 0) return "ping";
  if (strcmp(t, "pong") == 0) return "pong";
  if (strcmp(t, "mc") == 0 || strcmp(t, "manual_control") == 0) return "ручное управление";
  if (strcmp(t, "stop") == 0 || strcmp(t, "stop_control") == 0) return "стоп";
  if (strcmp(t, "raw") == 0 || strcmp(t, "raw_test") == 0) return "RAW test";
  if (strcmp(t, "ack") == 0) return "ACK";
  if (strcmp(t, "rng") == 0) return "дальностный тест";
  if (strcmp(t, "rng_ack") == 0) return "ответ range test";
  return t;
}

inline uint32_t protocolGetSeq(const JsonDocument& doc) {
  return doc["seq"] | 0U;
}

inline const char* protocolGetMid(const JsonDocument& doc) {
  if (doc["mid"].is<const char*>()) return doc["mid"];
  return doc["message_id"] | "";
}

inline unsigned long protocolGetTs(const JsonDocument& doc) {
  if (doc["ts"].is<unsigned long>()) return doc["ts"];
  return doc["timestamp_ms"] | 0UL;
}

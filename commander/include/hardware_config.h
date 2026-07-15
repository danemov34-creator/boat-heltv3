#pragma once



// Heltec WiFi LoRa 32 V3 — Commander (ARGO)

// SX1262 863-928 MHz, EU868



constexpr const char* kRole = "CMD";

constexpr const char* kDeviceName = "ARGO Heltec Commander";

constexpr const char* kFirmwareVersion = "0.3.0-heltec";

#ifndef ARGO_WIFI_SSID_PREFIX
#define ARGO_WIFI_SSID_PREFIX "BOAT_ARGO"
#endif
#ifndef ARGO_VEHICLE_ID
#define ARGO_VEHICLE_ID ""
#endif
#ifndef ARGO_NODE_ID
#define ARGO_NODE_ID ""
#endif
#ifndef ARGO_IDENTITY_LEGACY_SEED
#define ARGO_IDENTITY_LEGACY_SEED 0
#endif

constexpr const char* kApSsidPrefix = ARGO_WIFI_SSID_PREFIX;

constexpr const char* kDefaultApPassword = "boatbrain123";

constexpr const char* kDefaultVehicleId = ARGO_VEHICLE_ID;

constexpr const char* kDefaultNodeId = ARGO_NODE_ID;



constexpr int kUsbBaud = 115200;



// SX1262 SPI

constexpr int kLoraCsPin = 8;

constexpr int kLoraSckPin = 9;

constexpr int kLoraMosiPin = 10;

constexpr int kLoraMisoPin = 11;

constexpr int kLoraRstPin = 12;

constexpr int kLoraBusyPin = 13;

constexpr int kLoraDio1Pin = 14;

constexpr int kVextPin = 36;  // active LOW — powers OLED + LoRa RF



// Onboard OLED

constexpr int kOledSdaPin = 17;

constexpr int kOledSclPin = 18;

constexpr int kOledRstPin = 21;



// Onboard user button

constexpr int kOnboardButtonPin = 0;



// Optional external hardware (reserve for carrier board)

constexpr int kExternalServiceButtonPin = 2;

constexpr bool kUseExternalServiceButton = false;



constexpr int kExternalLedSystemPin = 47;

constexpr int kExternalLedLinkPin = 48;

constexpr bool kUseExternalLeds = false;

constexpr bool kLedActiveHigh = true;



// LoRa RF (EU868) — must match transmitter

constexpr float kLoraFreqMhz = 868.0f;

constexpr float kLoraBandwidthKhz = 125.0f;

constexpr uint8_t kLoraSpreadingFactor = 7;

constexpr uint8_t kLoraCodingRate = 5;

constexpr uint8_t kLoraSyncWord = 0x12;

constexpr int8_t kLoraTxPowerDbm = 14;

constexpr uint16_t kLoraPreambleLen = 8;

constexpr float kLoraTcxoVoltage = 1.8f;

constexpr size_t kLoraMaxLineBytes = 220;



constexpr unsigned long kButtonDebounceMs = 50;

constexpr unsigned long kButtonLongPressMs = 5000;

constexpr unsigned long kButtonSafeModeMs = 10000;



constexpr unsigned long kVehicleHeartbeatPhaseMs = 1500;

constexpr unsigned long kTransmitterTimeoutMs = 5000;

constexpr unsigned long kApAutoStopDefaultMs = 300000;



// Apply LoRa manual_control (mc) to FC via MAVLink MANUAL_CONTROL (local TX failover).
constexpr bool kLoraMcToFcEnabled = true;
// Cap throttle for boat safety (MANUAL_CONTROL z is 0..1000).
constexpr uint16_t kLoraMcThrottleCap = 400;

constexpr char kConfigPath[] = "/config.json";


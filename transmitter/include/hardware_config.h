#pragma once



// Heltec WiFi LoRa 32 V3 — Transmitter (ARGO)

// SX1262 863-928 MHz, EU868



constexpr const char* kRole = "TX";

constexpr const char* kDeviceName = "ARGO Heltec Transmitter";

constexpr const char* kFirmwareVersion = "0.3.0-heltec";

constexpr const char* kApSsidPrefix = "ARGO_TX";

constexpr const char* kDefaultApPassword = "boatbrain123";

constexpr const char* kDefaultFleetId = "fleet-default";

constexpr const char* kDefaultTransmitterId = "TX-001";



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



// Onboard OLED (SSD1306 I2C)

constexpr int kOledSdaPin = 17;

constexpr int kOledSclPin = 18;

constexpr int kOledRstPin = 21;



// Onboard user button (active LOW, INPUT_PULLUP)

constexpr int kOnboardButtonPin = 0;



// Optional external hardware — disabled until soldered; set pins + flags to enable

constexpr int kExternalServiceButtonPin = 2;

constexpr bool kUseExternalServiceButton = false;



constexpr int kExternalLedSystemPin = 47;

constexpr int kExternalLedLinkPin = 48;

constexpr bool kUseExternalLeds = false;

constexpr bool kLedActiveHigh = true;



// LoRa RF (EU868)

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



constexpr unsigned long kLinkTimeoutMs = 5000;

constexpr unsigned long kApAutoStopDefaultMs = 300000;

// TX gateway: start Wi‑Fi AP + web UI automatically (operator menu / joystick).
constexpr bool kAutoStartWebApOnBoot = true;

constexpr bool kAllowUnboundDirectSingleMock = true;
constexpr unsigned long kPultInputTimeoutMs = 500;
constexpr int kPultDeadzone = 40;
constexpr uint8_t kManualControlSendRateHz = 5;

// QA detection phase: read-only pult status, no LoRa manual_control runtime.
constexpr bool kPultDetectionPhaseOnly = true;
constexpr bool kPultControlRuntimeEnabled = false;

// M.HELTec.ROLLBACK.PULT.1 — feature freeze (code may remain, UI/runtime off).
constexpr bool kPultFeatureVisible = false;
constexpr bool kPultRuntimeEnabled = false;
constexpr bool kUsbHidVisibleInMainUi = false;
constexpr bool kDirectSingleControlEnabled = false;
constexpr bool kControlAllowed = false;

// Local BT/USB gamepad via browser → LoRa mc when NSU station is offline.
// ESP32 onboard BT host is NOT used (would require Bluepad32/IDF rewrite).
// Operator pairs Xbox to the PC, opens TX Web UI, Gamepad API reads the pad.
constexpr bool kLocalJoystickFailoverEnabled = true;

// NSU USB Serial gateway (M.HELTec.GATEWAY.NSU.1)
constexpr bool kUsbSerialNsuEnabled = true;
constexpr bool kDebugLogsOnUsbSerial = false;
constexpr bool kUsbProtocolMode = true;
constexpr size_t kNsuMaxLineBytes = 512;
constexpr unsigned long kNsuUsbHeartbeatIntervalMs = 1500;
constexpr unsigned long kNsuPingTimeoutMs = 8000;
constexpr unsigned long kNsuBootAnnounceDelayMs = 100;
constexpr unsigned long kNsuPingRetryIntervalMs = 2000;
constexpr uint8_t kNsuPingMaxRetries = 3;
constexpr bool kNsuPingTraceDiagnostics = false;

constexpr char kConfigPath[] = "/config.json";


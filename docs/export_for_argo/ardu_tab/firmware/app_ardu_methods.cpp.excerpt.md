# App wrappers (excerpt from `commander/src/app.cpp` / `app.h`)

Public methods on `App`:

```cpp
void getArduStatusJson(JsonDocument& doc) const;
void getArduParamsJson(JsonDocument& doc, const char* group) const;
bool arduFetchParams(String& error);
bool arduRequestParam(const char* id, String& error);
bool arduSetParam(const char* id, float value, int type, String& error);
bool arduSaveParams(const char* confirm, String& error);  // confirm == "SAVE_PARAMS"
bool arduStartStreams(String& error);
bool arduApplyRadioCalibration(JsonDocument& body, String& error);
bool arduSetServoPwm(uint8_t servo, uint16_t pwm, const char* confirm, String& error);
```

Radio apply expects:

```json
{ "channels": [ { "ch": 1, "min": 1100, "max": 1900, "trim": 1500 } ] }
```

Servo move confirm string: `SERVO_OUTPUT_MOVE`.

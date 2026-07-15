#include "app.h"

#include "hardware_config.h"

App app;

void setup() { app.init(); }

void loop() { app.update(); }

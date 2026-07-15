#include <Arduino.h>
#include <Wire.h>

#define I2C_SDA_PIN 4
#define I2C_SCL_PIN 5

static const uint8_t kTroykaAddrs[] = {0x18, 0x19, 0x68, 0x69, 0x1C, 0x1E, 0x5C, 0x5D};

static void printPinLevels(int sda_pin, int scl_pin) {
  pinMode(sda_pin, INPUT);
  pinMode(scl_pin, INPUT);
  Serial.print("  idle SDA(GP");
  Serial.print(sda_pin);
  Serial.print(")=");
  Serial.print(digitalRead(sda_pin) ? "HIGH" : "LOW");
  Serial.print("  SCL(GP");
  Serial.print(scl_pin);
  Serial.print(")=");
  Serial.println(digitalRead(scl_pin) ? "HIGH" : "LOW");
}

static void probeAddrs(const char *label) {
  Serial.println(label);
  byte count = 0;
  for (byte address = 1; address < 127; address++) {
    Wire.beginTransmission(address);
    byte error = Wire.endTransmission();
    if (error == 0) {
      Serial.print("  found 0x");
      if (address < 16) Serial.print("0");
      Serial.println(address, HEX);
      count++;
    }
  }
  if (count == 0) {
    Serial.println("  no devices");
  } else {
    Serial.print("  total: ");
    Serial.println(count);
  }
}

static void probeTroykaAddrs() {
  Serial.println("Troyka address probe (error: 0=ACK 2=NACK 4=other 5=timeout):");
  for (size_t i = 0; i < sizeof(kTroykaAddrs); ++i) {
    const uint8_t address = kTroykaAddrs[i];
    Wire.beginTransmission(address);
    const byte error = Wire.endTransmission();
    Serial.print("  0x");
    if (address < 16) Serial.print("0");
    Serial.print(address, HEX);
    Serial.print(" -> ");
    Serial.println(error);
  }
}

static void runBusScan(int sda_pin, int scl_pin, uint32_t hz) {
  Serial.println();
  Serial.print("Bus: SDA=GP");
  Serial.print(sda_pin);
  Serial.print(" SCL=GP");
  Serial.print(scl_pin);
  Serial.print(" @ ");
  Serial.print(hz / 1000);
  Serial.println(" kHz");
  printPinLevels(sda_pin, scl_pin);

  Wire.setSDA(sda_pin);
  Wire.setSCL(scl_pin);
  Wire.begin();
  Wire.setClock(hz);

  probeTroykaAddrs();
  probeAddrs("Full scan:");
}

void setup() {
  Serial.begin(115200);
  delay(2000);

  Serial.println();
  Serial.println("Pico 2 I2C scanner (debug)");
  Serial.println("Default: GP4=SDA, GP5=SCL");
}

void loop() {
  runBusScan(I2C_SDA_PIN, I2C_SCL_PIN, 100000);
  runBusScan(I2C_SCL_PIN, I2C_SDA_PIN, 100000);  // swapped test
  runBusScan(I2C_SDA_PIN, I2C_SCL_PIN, 50000);   // slow clock

  Serial.println("---");
  delay(3000);
}

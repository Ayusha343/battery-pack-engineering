#include <Wire.h>
#include <INA226_WE.h>

#define I2C_SDA 8
#define I2C_SCL 9
#define INA226_ADDR 0x44

INA226_WE ina226 = INA226_WE(INA226_ADDR);

const float VOLTAGE_DIVIDER = 11.0;
const float SHUNT_RESISTANCE = 0.00075; // 75mV / 100A
const float MAX_CURRENT = 100.0;

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000); // Wait for serial monitor

  Serial.println("\n--- INA226 Hardware Test ---");
  Wire.begin(I2C_SDA, I2C_SCL);

  if (!ina226.init()) {
    Serial.println("[FAIL] INA226 not found at 0x40. Check SDA(GPIO8), SCL(GPIO9), and 3.3V power.");
    while (1);
  }

  ina226.setResistorRange(SHUNT_RESISTANCE, MAX_CURRENT);
  ina226.setConversionTime(INA226_CONV_TIME_8244, INA226_CONV_TIME_8244);
  ina226.setAverage(INA226_AVERAGE_16);
  
  Serial.println("[PASS] INA226 initialized successfully.");
}

void loop() {
  float busVoltage = ina226.getBusVoltage_V();
  float rawShuntVolts = ina226.getShuntVoltage_mV() / 1000.0;
  float packVoltage = busVoltage * VOLTAGE_DIVIDER;
  float currentA = ina226.getCurrent_A();
  float powerW = packVoltage * currentA;

  Serial.print("Divider VBUS: "); Serial.print(busVoltage, 3); Serial.print(" V | ");
  Serial.print("Actual Pack V: "); Serial.print(packVoltage, 2); Serial.print(" V | ");
  Serial.print("Shunt Current: "); Serial.print(currentA, 3); Serial.print(" A | ");
  Serial.print("Power: "); Serial.print(powerW, 2); Serial.println(" W");

  delay(1000);
}
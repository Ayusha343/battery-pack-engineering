#include <Wire.h>
#include <INA226_WE.h>

#define I2C_SDA 8
#define I2C_SCL 9
#define INA226_ADDR 0x44

INA226_WE ina226 = INA226_WE(INA226_ADDR);

// --- LINEAR CALIBRATION CONSTANTS (From Bench Regression) ---
// Voltage: V_cal = V_CAL_SLOPE * V_raw + V_CAL_OFFSET
const float V_CAL_SLOPE  = 0.964433f;
const float V_CAL_OFFSET = -0.013969f;

// Current: I_cal = I_CAL_SLOPE * I_raw + I_CAL_OFFSET
const float I_CAL_SLOPE  = 1.196042f;
const float I_CAL_OFFSET = 0.000143f;

// Set to -1.0f if you still need to flip current polarity in code, or 1.0f to keep as-is
const float CURRENT_SIGN   = 1.0f;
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
  float rawPackVoltage = busVoltage * VOLTAGE_DIVIDER;
  float packVoltage = (V_CAL_SLOPE * rawPackVoltage) + V_CAL_OFFSET;
  if (packVoltage < 0.0f) packVoltage = 0.0f;

  float rawCurrentA = ina226.getCurrent_A();
  float currentA = CURRENT_SIGN * ((I_CAL_SLOPE * rawCurrentA) + I_CAL_OFFSET);
  float powerW = packVoltage * currentA;

  Serial.print("Divider VBUS: "); Serial.print(busVoltage, 4); Serial.print(" V | ");
  Serial.print("Actual Pack V: "); Serial.print(packVoltage, 4); Serial.print(" V | ");
  Serial.print("Shunt Current: "); Serial.print(currentA, 4); Serial.print(" A | ");
  Serial.print("Power: "); Serial.print(powerW, 3); Serial.println(" W");

  delay(1000);
}
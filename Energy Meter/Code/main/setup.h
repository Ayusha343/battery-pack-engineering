#ifndef SETUP_H
#define SETUP_H

#include <Arduino.h>

// --- ESP32-C3 SUPERMINI PIN DEFINITIONS ---
#define I2C_SDA     8
#define I2C_SCL     9
#define SD_CS       7
#define SD_SCK      4
#define SD_MISO     5
#define SD_MOSI     6
#define ALARM_LED_PIN 1

// --- HARDWARE CALIBRATION ---
#define INA226_ADDR            0x44
const float VOLTAGE_DIVIDER    = 11.0;
const float SHUNT_RESISTANCE   = 0.00075;
const float SHUNT_MAX_CURRENT  = 100.0;

// --- LINEAR CALIBRATION (bench regression) ---
const float V_CAL_SLOPE  = 0.964433f;
const float V_CAL_OFFSET = -0.013969f;
const float I_CAL_SLOPE  = 1.196042f;
const float I_CAL_OFFSET = 0.000143f;
const float CURRENT_SIGN = 1.0f;

// --- CHEMISTRY ---
enum BatteryChemistry : uint8_t {
  CHEM_LFP = 0,
  CHEM_NMC = 1,
  CHEM_LEAD_ACID = 2
};

// Per-cell values (index = BatteryChemistry)
const float CELL_NOM_V[3]    = {3.20f, 3.60f, 2.00f};
const float CELL_FULL_V[3]   = {3.65f, 4.20f, 2.40f};
const float CELL_CUTOFF_V[3] = {2.50f, 3.00f, 1.75f};   // defaults; user can override per cell

const float CELL_CUTOFF_MIN = 1.5f;
const float CELL_CUTOFF_MAX = 4.0f;
const int   MAX_CELLS       = 30;

// --- LIMITS & TIMERS ---
const float DEADBAND_A          = 0.015f;   // |I| below this is treated as 0
const float OPEN_RAIL_V         = 0.5f;     // pack voltage below this = no battery connected
const float UV_CLEAR_MARGIN_V   = 0.2f;     // pack volts above cutoff needed to clear UV
const unsigned long UV_TRIGGER_MS = 3000;
const unsigned long UV_CLEAR_MS   = 10000;
const unsigned long OC_TRIGGER_MS = 10000;
const unsigned long OC_CLEAR_MS   = 10000;
const float OC_LIMIT_MIN        = 1.0f;
const float OC_LIMIT_MAX        = 90.0f;    // INA226 range is 100 A; keep margin
const float DEFAULT_OC_LIMIT_A  = 60.0f;

// --- FIRST-BOOT DEFAULTS (overwritten by NVS once saved) ---
const char* const DEFAULT_AP_SSID = "EV_Energy_Logger";
const char* const DEFAULT_AP_PASS = "12345678";
const uint16_t DEFAULT_SERIES     = 4;
const float DEFAULT_CAPACITY_AH   = 15.0f;

#endif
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

// --- HARDWARE CALIBRATION ---
#define INA226_ADDR            0x44        // Verified I2C address
const float VOLTAGE_DIVIDER    = 11.0;     // 100k + 10k precision divider ratio
const float SHUNT_RESISTANCE   = 0.00075;  // 75mV / 100A FL-2C brass shunt (0.00075 Ohms)
const float SHUNT_MAX_CURRENT  = 100.0;    // 100A rating

// --- LINEAR CALIBRATION CONSTANTS (From Bench Regression) ---
// Voltage: V_cal = V_CAL_SLOPE * V_raw + V_CAL_OFFSET
const float V_CAL_SLOPE  = 0.964433f;
const float V_CAL_OFFSET = -0.013969f;

// Current: I_cal = I_CAL_SLOPE * I_raw + I_CAL_OFFSET
const float I_CAL_SLOPE  = 1.196042f;
const float I_CAL_OFFSET = 0.000143f;

// Set to -1.0f if you still need to flip current polarity in code, or 1.0f to keep as-is
const float CURRENT_SIGN   = 1.0f;

// --- DEFAULT FALLBACK CONFIGURATION (Overwritten by NVS Web Settings)
const char* const DEFAULT_AP_SSID = "EV_Energy_Logger";
const char* const DEFAULT_AP_PASS = "12345678";
const float DEFAULT_DESIGN_V      = 36.0;   // Default nominal pack voltage (e.g., 36V LFP/NMC)
const float DEFAULT_CAPACITY_AH   = 15.0;   // Default pack capacity in Ah

#endif
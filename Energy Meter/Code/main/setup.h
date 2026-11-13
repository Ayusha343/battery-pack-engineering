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

// --- DEFAULT FALLBACK CONFIGURATION (Overwritten by NVS Web Settings)
const char* const DEFAULT_AP_SSID = "EV_Energy_Logger";
const char* const DEFAULT_AP_PASS = "12345678";
const float DEFAULT_DESIGN_V      = 36.0;   // Default nominal pack voltage (e.g., 36V LFP/NMC)
const float DEFAULT_CAPACITY_AH   = 15.0;   // Default pack capacity in Ah

#endif
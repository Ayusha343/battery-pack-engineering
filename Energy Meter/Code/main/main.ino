#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <math.h>
#include <ESPAsyncWebServer.h>
#include <INA226_WE.h>
#include <Preferences.h>
#include "setup.h"
#include "web.h"

// --- OBJECTS ---
INA226_WE ina226 = INA226_WE(INA226_ADDR);
AsyncWebServer server(80);
Preferences preferences;

// --- CONFIG (persisted in NVS) ---
uint8_t  batteryChem    = CHEM_LFP;
uint16_t seriesInput    = DEFAULT_SERIES;     // cells, or 12V blocks for lead acid
float    capacityAh     = DEFAULT_CAPACITY_AH;
float    cutoffOverride = 0.0f;               // V/cell, 0 = chemistry default
float    ocLimitA       = DEFAULT_OC_LIMIT_A;

// --- DERIVED (from config) ---
int   cellCount     = 4;
float cutoffPerCell = 2.5f;
float packCutoffV   = 10.0f;
float packFullV     = 14.6f;

// --- RUNTIME ---
float remainingAh = DEFAULT_CAPACITY_AH;
unsigned long lastSampleTime = 0;
unsigned long idleTimer = 0;
bool isPaused = false;
bool isIdleRate = false;

// --- LOG FILE HANDLE ---
const unsigned long LOG_FLUSH_MS = 10000UL;   // flush to SD every 10 s
bool logOpen = false;
unsigned long lastFlushMs = 0;
char pendingMarker[48] = "";
bool markerPending = false;
bool flushRequested = false;

// --- NVS WRITE CONTROL ---
const unsigned long NVS_SOC_CHECK_MS = 300000UL;  // check SoC for saving every 5 min
const float NVS_SOC_DELTA_FRAC       = 0.005f;    // save when SoC moved by 0.5% of capacity
float lastSavedRemAh = -1.0f;

float busVoltage = 0.0f, packVoltage = 0.0f, currentA = 0.0f, powerW = 0.0f;
double totalDischargeAh = 0.0, totalChargeAh = 0.0, totalDischargeWh = 0.0;
float socPct = 100.0f;

// --- ALARMS ---
struct Timer { bool running = false; unsigned long start = 0; };
Timer uvTrig, uvClr, ocTrig, ocClr;
bool uvActive = false;
bool ocActive = false;

char currentLogFilename[32] = "";
File logFile;

// --- HELPERS ---
int computeCellCount(uint8_t chem, uint16_t input) {
  return (chem == CHEM_LEAD_ACID) ? (int)input * 6 : (int)input;
}

void queueMarker(const char* tag) {
  snprintf(pendingMarker, sizeof(pendingMarker), "# %s at_ms=%lu", tag, millis());
  markerPending = true;
}

void recomputeDerived() {
  cellCount     = computeCellCount(batteryChem, seriesInput);
  cutoffPerCell = (cutoffOverride > 0.0f) ? cutoffOverride : CELL_CUTOFF_V[batteryChem];
  packCutoffV   = cutoffPerCell * cellCount;
  packFullV     = CELL_FULL_V[batteryChem] * cellCount;
}

bool nvsPutFloat(const char* key, float v) {
  if (preferences.putFloat(key, v) == 0) {
    Serial.printf("[NVS] write failed: %s\n", key);
    return false;
  }
  return true;
}

void nvsPutFloatIfChanged(const char* key, float v) {
  if (preferences.getFloat(key, NAN) == v) return;   // NaN default always differs, so first write happens
  nvsPutFloat(key, v);
}

void nvsPutUCharIfChanged(const char* key, uint8_t v) {
  if (preferences.getUChar(key, 0xFF) == v) return;
  if (preferences.putUChar(key, v) == 0) Serial.printf("[NVS] write failed: %s\n", key);
}

void nvsPutUShortIfChanged(const char* key, uint16_t v) {
  if (preferences.getUShort(key, 0xFFFF) == v) return;
  if (preferences.putUShort(key, v) == 0) Serial.printf("[NVS] write failed: %s\n", key);
}

// Saves SoC only if it moved enough since the last save, unless forced
void saveRemAhNvs(bool force = false) {
  if (!force && lastSavedRemAh >= 0.0f &&
      fabsf(remainingAh - lastSavedRemAh) < capacityAh * NVS_SOC_DELTA_FRAC) return;
  if (nvsPutFloat("rem_ah", remainingAh)) lastSavedRemAh = remainingAh;
}

void saveConfigNvs() {
  nvsPutUCharIfChanged("chem", batteryChem);
  nvsPutUShortIfChanged("series", seriesInput);
  nvsPutFloatIfChanged("capacity_ah", capacityAh);
  nvsPutFloatIfChanged("cut_cell", cutoffOverride);
  nvsPutFloatIfChanged("oc_a", ocLimitA);
  saveRemAhNvs(true);   // capacity change resets SoC baseline
}

// Returns true once cond has been continuously true for ms milliseconds
bool holdFor(Timer &t, bool cond, unsigned long now, unsigned long ms) {
  if (!cond) { t.running = false; return false; }
  if (!t.running) { t.running = true; t.start = now; }
  return (now - t.start) >= ms;
}

void updateAlarms(unsigned long now) {
  bool uvCond = (packVoltage > OPEN_RAIL_V) && (packVoltage < packCutoffV);
  bool uvSafe = (packVoltage >= packCutoffV + UV_CLEAR_MARGIN_V);
  bool ocCond = (fabsf(currentA) > ocLimitA);
  bool ocSafe = !ocCond;

  if (!uvActive) {
    if (holdFor(uvTrig, uvCond, now, UV_TRIGGER_MS)) {
      uvActive = true; uvClr.running = false;
      Serial.println("[ALARM] Undervoltage ON");
    }
  } else {
    if (holdFor(uvClr, uvSafe, now, UV_CLEAR_MS)) {
      uvActive = false; uvTrig.running = false;
      Serial.println("[ALARM] Undervoltage cleared");
    }
  }

  if (!ocActive) {
    if (holdFor(ocTrig, ocCond, now, OC_TRIGGER_MS)) {
      ocActive = true; ocClr.running = false;
      Serial.println("[ALARM] Overcurrent ON");
    }
  } else {
    if (holdFor(ocClr, ocSafe, now, OC_CLEAR_MS)) {
      ocActive = false; ocTrig.running = false;
      Serial.println("[ALARM] Overcurrent cleared");
    }
  }
}

// Non-blocking LED pattern: 3 quick flashes, then a pause. Runs every loop().
void serviceAlarmLed(unsigned long now) {
  static uint8_t step = 0;
  static unsigned long stepStart = 0;
  static const uint16_t pattern[] = {120, 120, 120, 120, 120, 120, 600};
  const uint8_t patternLen = sizeof(pattern) / sizeof(pattern[0]);

  bool alarm = uvActive || ocActive;
  if (!alarm) {
    digitalWrite(ALARM_LED_PIN, LOW);
    step = 0;
    stepStart = now;
    return;
  }
  if (now - stepStart >= pattern[step]) {
    stepStart = now;
    step = (step + 1) % patternLen;
  }
  bool on = (step < 6) && (step % 2 == 0);
  digitalWrite(ALARM_LED_PIN, on ? HIGH : LOW);
}

void openLogFile() {
  logFile = SD.open(currentLogFilename, FILE_APPEND);
  logOpen = (bool)logFile;
  lastFlushMs = millis();
  if (!logOpen) Serial.println("[ERROR] Log file open failed");
}

void initLogFile() {
  int fileIndex = 1;
  snprintf(currentLogFilename, sizeof(currentLogFilename), "/LOG_%03d.csv", fileIndex);
  while (SD.exists(currentLogFilename)) {
    fileIndex++;
    snprintf(currentLogFilename, sizeof(currentLogFilename), "/LOG_%03d.csv", fileIndex);
  }
  File hdr = SD.open(currentLogFilename, FILE_WRITE);
  if (hdr) {
    hdr.println("Time_ms,Voltage_V,Current_A,Power_W,SoC_Pct,Discharge_Ah,Energy_Wh,Rate_Hz,Alarm");
    hdr.close();
    Serial.printf("[OK] Created log file: %s\n", currentLogFilename);
  }
  openLogFile();
}

// --- SETUP ---
void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 4000);

  pinMode(ALARM_LED_PIN, OUTPUT);
  digitalWrite(ALARM_LED_PIN, LOW);

  // 1. Load NVS
  preferences.begin("ev_logger", false);
  batteryChem    = preferences.getUChar("chem", CHEM_LFP);
  if (batteryChem > CHEM_LEAD_ACID) batteryChem = CHEM_LFP;
  seriesInput    = preferences.getUShort("series", DEFAULT_SERIES);
  if (seriesInput < 1) seriesInput = DEFAULT_SERIES;
  capacityAh     = preferences.getFloat("capacity_ah", DEFAULT_CAPACITY_AH);
  cutoffOverride = preferences.getFloat("cut_cell", 0.0f);
  if (cutoffOverride != 0.0f && (cutoffOverride < CELL_CUTOFF_MIN || cutoffOverride > CELL_CUTOFF_MAX))
    cutoffOverride = 0.0f;
  ocLimitA       = preferences.getFloat("oc_a", DEFAULT_OC_LIMIT_A);
  if (ocLimitA < OC_LIMIT_MIN || ocLimitA > OC_LIMIT_MAX) ocLimitA = DEFAULT_OC_LIMIT_A;
  recomputeDerived();
  remainingAh = preferences.getFloat("rem_ah", capacityAh);
  lastSavedRemAh = remainingAh;   // loaded value is already in NVS, don't rewrite it

  // 2. INA226
  Wire.begin(I2C_SDA, I2C_SCL);
  if (!ina226.init()) {
    Serial.println("[ERROR] INA226 not found at 0x44!");
  } else {
    ina226.setResistorRange(SHUNT_RESISTANCE, SHUNT_MAX_CURRENT);
    ina226.setConversionTime(INA226_CONV_TIME_8244, INA226_CONV_TIME_8244);
    ina226.setAverage(INA226_AVERAGE_16);
    Serial.println("[OK] INA226 Initialized.");
  }

  // 3. SD
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS)) {
    Serial.println("[ERROR] MicroSD Card Mount Failed!");
  } else {
    Serial.println("[OK] MicroSD Card Mounted.");
    initLogFile();
  }

  // 4. Wi-Fi AP
  WiFi.disconnect(true, true);
  delay(100);
  WiFi.mode(WIFI_AP);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  bool apSuccess = WiFi.softAP(DEFAULT_AP_SSID, DEFAULT_AP_PASS, 1, false, 4);
  if (apSuccess) {
    Serial.print("[OK] Wi-Fi AP Active: "); Serial.println(DEFAULT_AP_SSID);
    Serial.print("[OK] Dashboard IP: http://"); Serial.println(WiFi.softAPIP());
  } else {
    Serial.println("[ERROR] Failed to start Wi-Fi Access Point!");
  }

  // 5. Routes
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send_P(200, "text/html", index_html);
  });

  server.on("/telemetry", HTTP_GET, [](AsyncWebServerRequest *request){
    String json = "{";
    json += "\"v\":" + String(packVoltage, 2) + ",";
    json += "\"i\":" + String(currentA, 2) + ",";
    json += "\"p\":" + String(powerW, 2) + ",";
    json += "\"soc\":" + String(socPct, 1) + ",";
    json += "\"dah\":" + String(totalDischargeAh, 3) + ",";
    json += "\"dwh\":" + String(totalDischargeWh, 2) + ",";
    json += "\"rate\":" + String(isIdleRate ? 0.1 : 1.0) + ",";
    json += "\"paused\":" + String(isPaused ? "true" : "false") + ",";
    json += "\"uv\":" + String(uvActive ? "true" : "false") + ",";
    json += "\"oc\":" + String(ocActive ? "true" : "false") + ",";
    json += "\"cutoff\":" + String(packCutoffV, 2) + ",";
    json += "\"ocLimit\":" + String(ocLimitA, 1);
    json += "}";
    request->send(200, "application/json", json);
  });

  server.on("/control", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("action")) {
      String action = request->getParam("action")->value();
      if (action == "pause") {
        isPaused = !isPaused;
      } else if (action == "resetsoc") {
        remainingAh = capacityAh;
        socPct = 100.0f;
        totalDischargeAh = 0.0;
        totalChargeAh = 0.0;
        totalDischargeWh = 0.0;
        saveRemAhNvs(true);
        queueMarker("SOC_RESET");
      }
    }
    String res = "{\"paused\":" + String(isPaused ? "true" : "false") +
                 ",\"soc\":" + String(socPct, 1) +
                 ",\"dah\":" + String(totalDischargeAh, 3) +
                 ",\"dwh\":" + String(totalDischargeWh, 2) + "}";
    request->send(200, "application/json", res);
  });

  // Read current config for the dashboard form
  server.on("/config/get", HTTP_GET, [](AsyncWebServerRequest *request){
    String json = "{";
    json += "\"chem\":" + String(batteryChem) + ",";
    json += "\"series\":" + String(seriesInput) + ",";
    json += "\"ah\":" + String(capacityAh, 2) + ",";
    json += "\"cut\":" + String(cutoffOverride, 2) + ",";
    json += "\"oc\":" + String(ocLimitA, 1) + ",";
    json += "\"cells\":" + String(cellCount) + ",";
    json += "\"cutPerCell\":" + String(cutoffPerCell, 2) + ",";
    json += "\"packCutoff\":" + String(packCutoffV, 2);
    json += "}";
    request->send(200, "application/json", json);
  });

  // Validated config update. Alarms are not cleared here.
  server.on("/config", HTTP_GET, [](AsyncWebServerRequest *request){
    if (!(request->hasParam("chem") && request->hasParam("series") && request->hasParam("ah") &&
          request->hasParam("cut") && request->hasParam("oc"))) {
      request->send(400, "text/plain", "Missing parameters");
      return;
    }
    int   chem   = request->getParam("chem")->value().toInt();
    int   series = request->getParam("series")->value().toInt();
    float ah     = request->getParam("ah")->value().toFloat();
    float cut    = request->getParam("cut")->value().toFloat();
    float oc     = request->getParam("oc")->value().toFloat();

    if (chem < 0 || chem > CHEM_LEAD_ACID) {
      request->send(400, "text/plain", "Invalid chemistry"); return;
    }
    if (series < 1 || computeCellCount(chem, series) > MAX_CELLS) {
      request->send(400, "text/plain", "Series out of range (max 30 cells; lead acid max 5 blocks)"); return;
    }
    if (ah <= 0.0f) {
      request->send(400, "text/plain", "Capacity must be above 0"); return;
    }
    if (cut != 0.0f && (cut < CELL_CUTOFF_MIN || cut > CELL_CUTOFF_MAX)) {
      request->send(400, "text/plain", "Cutoff per cell must be 1.5-4.0 V (0 = default)"); return;
    }
    if (oc < OC_LIMIT_MIN || oc > OC_LIMIT_MAX) {
      request->send(400, "text/plain", "Overcurrent limit must be 1-90 A"); return;
    }

    bool baselineChanged = (ah != capacityAh) ||
                           ((uint8_t)chem != batteryChem) ||
                           ((uint16_t)series != seriesInput);

    batteryChem    = (uint8_t)chem;
    seriesInput    = (uint16_t)series;
    capacityAh     = ah;
    cutoffOverride = cut;
    ocLimitA       = oc;

    if (baselineChanged) {
      remainingAh = capacityAh;
      queueMarker("CONFIG_BASELINE_RESET");
    } else {
      remainingAh = min(remainingAh, capacityAh);
    }

    recomputeDerived();
    saveConfigNvs();
    request->send(200, "text/plain", "OK");
  });

  server.on("/files", HTTP_GET, [](AsyncWebServerRequest *request){
    File root = SD.open("/");
    String json = "[";
    File file = root.openNextFile();
    bool first = true;
    while (file) {
      if (!file.isDirectory()) {
        String fileName = String(file.name());
        if (fileName.startsWith("/")) fileName = fileName.substring(1);
        if (fileName.startsWith("LOG_")) {
          if (!first) json += ",";
          json += "{\"name\":\"" + fileName + "\",\"size\":" + String(file.size()) + "}";
          first = false;
        }
      }
      file = root.openNextFile();
    }
    json += "]";
    request->send(200, "application/json", json);
  });

  server.on("/download", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("file")) {
      String filename = "/" + request->getParam("file")->value();
      filename.replace("//", "/");
      if (SD.exists(filename)) {
        flushRequested = true;
        request->send(SD, filename, "text/csv");
        return;
      }
    }
    request->send(404, "text/plain", "File not found");
  });

  server.begin();
}

// --- LOOP ---
void loop() {
  unsigned long now = millis();
  unsigned long targetInterval = isIdleRate ? 10000 : 1000;

  if (now - lastSampleTime >= targetInterval) {
    unsigned long elapsedMs = now - lastSampleTime;
    lastSampleTime = now;

    // 1. Sensors + calibration
    busVoltage = ina226.getBusVoltage_V();
    float rawPack = busVoltage * VOLTAGE_DIVIDER;
    packVoltage = max(0.0f, V_CAL_SLOPE * rawPack + V_CAL_OFFSET);

    float calI = CURRENT_SIGN * (I_CAL_SLOPE * ina226.getCurrent_A() + I_CAL_OFFSET);
    currentA = (fabsf(calI) < DEADBAND_A) ? 0.0f : calI;   // deadband before everything else
    powerW = packVoltage * currentA;

    // 2. Idle rate hysteresis
    if (fabsf(currentA) < 0.5f) {
      if (now - idleTimer > 30000) isIdleRate = true;
    } else {
      isIdleRate = false;
      idleTimer = now;
    }

    // 3. Alarms (evaluated even when logging is paused)
    updateAlarms(now);

    // NVS SoC checkpoint: every 5 min, saved only if SoC moved >= 0.5% of capacity
    static unsigned long lastNvsCheck = 0;
    if (now - lastNvsCheck >= NVS_SOC_CHECK_MS) {
      lastNvsCheck = now;
      saveRemAhNvs();
    }

    // 4. Integration, SoC, logging (only when not paused)
    if (!isPaused) {
      // Auto-reset to 100% at chemistry full voltage when charge current tapers
      if (packVoltage >= 0.98f * packFullV && currentA > 0.0f && currentA < 0.2f) {
        remainingAh = capacityAh;
      }

      double hoursElapsed = (double)elapsedMs / 3600000.0;
      if (currentA < 0) {
        float consumedAh = fabsf(currentA) * (float)hoursElapsed;
        totalDischargeAh += consumedAh;
        totalDischargeWh += fabsf(powerW) * hoursElapsed;
        remainingAh = max(0.0f, remainingAh - consumedAh);
      } else if (currentA > 0) {
        float addedAh = currentA * (float)hoursElapsed;
        totalChargeAh += addedAh;
        remainingAh = min(capacityAh, remainingAh + addedAh);
      }

      socPct = (remainingAh / capacityAh) * 100.0f;

      int alarmBits = (uvActive ? 1 : 0) | (ocActive ? 2 : 0);
      if (!logOpen) openLogFile();
      if (logOpen) {
        if (markerPending) {
          logFile.println(pendingMarker);
          markerPending = false;
        }
        logFile.print(now); logFile.print(",");
        logFile.print(packVoltage, 2); logFile.print(",");
        logFile.print(currentA, 2); logFile.print(",");
        logFile.print(powerW, 2); logFile.print(",");
        logFile.print(socPct, 1); logFile.print(",");
        logFile.print(totalDischargeAh, 3); logFile.print(",");
        logFile.print(totalDischargeWh, 2); logFile.print(",");
        logFile.print(isIdleRate ? 0.1 : 1.0); logFile.print(",");
        logFile.println(alarmBits);
      }
    } else {
      idleTimer = now;
    }
  }

  if (logOpen && (flushRequested || now - lastFlushMs >= LOG_FLUSH_MS)) {
    logFile.flush();
    lastFlushMs = now;
    flushRequested = false;
  }

  serviceAlarmLed(millis());
}
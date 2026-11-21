#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <INA226_WE.h>
#include <Preferences.h>
#include "setup.h"
#include "web.h"

// --- OBJECTS ---
INA226_WE ina226 = INA226_WE(INA226_ADDR);
AsyncWebServer server(80);
Preferences preferences;

// --- RUNTIME VARIABLES ---
float designVoltage = DEFAULT_DESIGN_V;
float capacityAh = DEFAULT_CAPACITY_AH;
float remainingAh = DEFAULT_CAPACITY_AH;

unsigned long lastSampleTime = 0;
unsigned long idleTimer = 0;
bool isPaused = false;
bool isIdleRate = false;

float busVoltage = 0.0, packVoltage = 0.0, currentA = 0.0, powerW = 0.0;
double totalDischargeAh = 0.0, totalChargeAh = 0.0;
double totalDischargeWh = 0.0;
float socPct = 100.0;

char currentLogFilename[32] = "";
File logFile;

// --- HELPER: GENERATE UNIQUE CSV FILENAME ---
void initLogFile() {
  int fileIndex = 1;
  snprintf(currentLogFilename, sizeof(currentLogFilename), "/LOG_%03d.csv", fileIndex);
  while (SD.exists(currentLogFilename)) {
    fileIndex++;
    snprintf(currentLogFilename, sizeof(currentLogFilename), "/LOG_%03d.csv", fileIndex);
  }
  
  logFile = SD.open(currentLogFilename, FILE_WRITE);
  if (logFile) {
    logFile.println("Time_ms,Voltage_V,Current_A,Power_W,SoC_Pct,Discharge_Ah,Energy_Wh,Rate_Hz");
    logFile.close();
    Serial.printf("[OK] Created log file: %s\n", currentLogFilename);
  }
}

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 4000);

  // 1. Load NVS Preferences
  preferences.begin("ev_logger", false);
  designVoltage = preferences.getFloat("design_v", DEFAULT_DESIGN_V);
  capacityAh = preferences.getFloat("capacity_ah", DEFAULT_CAPACITY_AH);
  remainingAh = preferences.getFloat("rem_ah", capacityAh); // Load last known state of charge capacity

  // 2. Initialize I2C & INA226
  Wire.begin(I2C_SDA, I2C_SCL);
  if (!ina226.init()) {
    Serial.println("[ERROR] INA226 not found at 0x44!");
  } else {
    ina226.setResistorRange(SHUNT_RESISTANCE, SHUNT_MAX_CURRENT);
    ina226.setConversionTime(INA226_CONV_TIME_8244, INA226_CONV_TIME_8244);
    ina226.setAverage(INA226_AVERAGE_16);
    Serial.println("[OK] INA226 Initialized.");
  }

  // 3. Initialize SD Card
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS)) {
    Serial.println("[ERROR] MicroSD Card Mount Failed!");
  } else {
    Serial.println("[OK] MicroSD Card Mounted.");
    initLogFile();
  }

// 4. Start Wi-Fi Access Point with Error Checking
  WiFi.disconnect(true, true);
  delay(100);
  WiFi.mode(WIFI_AP);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  WiFi.softAP(DEFAULT_AP_SSID, DEFAULT_AP_PASS, 1);

  bool apSuccess = WiFi.softAP(DEFAULT_AP_SSID, DEFAULT_AP_PASS, 1, false, 4);
  
  if (apSuccess) {
    Serial.print("[OK] Wi-Fi AP Active: "); Serial.println(DEFAULT_AP_SSID);
    Serial.print("[OK] Dashboard IP: http://"); Serial.println(WiFi.softAPIP());
  } else {
    Serial.println("[ERROR] Failed to start Wi-Fi Access Point!");
  }

  // 5. Web Server Routes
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
    json += "\"paused\":" + String(isPaused ? "true" : "false");
    json += "}";
    request->send(200, "application/json", json);
  });

  server.on("/control", HTTP_GET, [](AsyncWebServerRequest *request){
    if(request->hasParam("action")) {
      String action = request->getParam("action")->value();
      if(action == "pause") {
        isPaused = !isPaused;
      }
    }
    request->send(200, "application/json", "{\"paused\":" + String(isPaused ? "true" : "false") + "}");
  });

  server.on("/config", HTTP_GET, [](AsyncWebServerRequest *request){
    if(request->hasParam("v") && request->hasParam("ah")) {
      designVoltage = request->getParam("v")->value().toFloat();
      capacityAh = request->getParam("ah")->value().toFloat();
      remainingAh = capacityAh; // Reset capacity baseline on new profile config
      preferences.putFloat("design_v", designVoltage);
      preferences.putFloat("capacity_ah", capacityAh);
      preferences.putFloat("rem_ah", remainingAh);
    }
    request->send(200, "text/plain", "OK");
  });

  server.on("/files", HTTP_GET, [](AsyncWebServerRequest *request){
    File root = SD.open("/");
    String json = "[";
    File file = root.openNextFile();
    bool first = true;
    while(file){
      if(!file.isDirectory()){
        String fileName = String(file.name());
        if (fileName.startsWith("/")) fileName = fileName.substring(1);
        if(fileName.startsWith("LOG_")) {
          if(!first) json += ",";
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
    if(request->hasParam("file")) {
      String filename = "/" + request->getParam("file")->value();
      filename.replace("//", "/");
      if(SD.exists(filename)) {
        request->send(SD, filename, "text/csv");
        return;
      }
    }
    request->send(404, "text/plain", "File not found");
  });

  server.begin();
}

void loop() {
  unsigned long currentMillis = millis();

  // Determine required sample interval (1000ms for active, 10000ms for idle < 0.5A)
  unsigned long targetInterval = isIdleRate ? 10000 : 1000;

  if (currentMillis - lastSampleTime >= targetInterval) {
    unsigned long elapsedMs = currentMillis - lastSampleTime;
    lastSampleTime = currentMillis;

    // 1. Read Sensors & Apply Linear Calibration
    busVoltage = ina226.getBusVoltage_V();
    float rawPackVoltage = busVoltage * VOLTAGE_DIVIDER;
    packVoltage = (V_CAL_SLOPE * rawPackVoltage) + V_CAL_OFFSET;
    if (packVoltage < 0.0f) packVoltage = 0.0f;

    float rawCurrentA = ina226.getCurrent_A();
    currentA = CURRENT_SIGN * ((I_CAL_SLOPE * rawCurrentA) + I_CAL_OFFSET);
    powerW = packVoltage * currentA;

    // 2. Dynamic Sampling Frequency Logic (Hysteresis)
    float absCurrent = abs(currentA);
    if (absCurrent < 0.5) {
      if (millis() - idleTimer > 30000) { // If idle for > 30 seconds
        isIdleRate = true;
      }
    } else {
      isIdleRate = false;
      idleTimer = millis(); // Reset idle clock on activity
    }

    // 3. Coulomb Counting & SoC Integration (Only when not paused)
    // Auto-reset to 100% if battery is fully charged (e.g. voltage reaches design voltage and charging stops)
    if (packVoltage >= (designVoltage * 0.98) && currentA > 0 && currentA < 0.2) {
      remainingAh = capacityAh;
    }
    if (!isPaused) {
      double hoursElapsed = (double)elapsedMs / 3600000.0;
      
      if (currentA < 0) {
        float consumedAh = abs(currentA) * hoursElapsed;
        totalDischargeAh += consumedAh;
        totalDischargeWh += abs(powerW) * hoursElapsed;
        remainingAh = max(0.0f, remainingAh - consumedAh);
      } else if (currentA > 0) {
        float addedAh = currentA * hoursElapsed;
        totalChargeAh += addedAh;
        remainingAh = min(capacityAh, remainingAh + addedAh);
      }

      // Calculate SoC Percentage & Periodic NVS backup (every 1 min)
      socPct = (remainingAh / capacityAh) * 100.0;
      static unsigned long lastNvsSave = 0;
      if (millis() - lastNvsSave > 60000) {
        lastNvsSave = millis();
        preferences.putFloat("rem_ah", remainingAh);
      }

      // 4. Log to SD Card CSV
      logFile = SD.open(currentLogFilename, FILE_APPEND);
      if (logFile) {
        logFile.print(currentMillis); logFile.print(",");
        logFile.print(packVoltage, 2); logFile.print(",");
        logFile.print(currentA, 2); logFile.print(",");
        logFile.print(powerW, 2); logFile.print(",");
        logFile.print(socPct, 1); logFile.print(",");
        logFile.print(totalDischargeAh, 3); logFile.print(",");
        logFile.print(totalDischargeWh, 2); logFile.print(",");
        logFile.println(isIdleRate ? 0.1 : 1.0);
        logFile.close();
      }
    }
    else {
      idleTimer = millis();
    }
  }
}
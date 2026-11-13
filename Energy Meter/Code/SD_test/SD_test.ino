#include <SPI.h>
#include <SD.h>

#define SD_SCK  4
#define SD_MISO 5
#define SD_MOSI 6
#define SD_CS   7

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000);

  Serial.println("\n--- MicroSD Module Read/Write Test ---");

  // Initialize custom SPI pins for ESP32-C3 SuperMini
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);

  if (!SD.begin(SD_CS)) {
    Serial.println("[FAIL] SD card initialization failed!");
    Serial.println("Check: 5V supply line, SPI wiring (GPIO 4,5,6,7), and FAT32 format.");
    while (1);
  }
  Serial.println("[PASS] SD Card mounted successfully.");

  uint8_t cardType = SD.cardType();
  if (cardType == CARD_NONE) {
    Serial.println("[FAIL] No SD card detected in slot.");
    return;
  }

  // 1. WRITE TEST
  Serial.println("Writing test data to /test.txt...");
  File file = SD.open("/test.txt", FILE_WRITE);
  if (file) {
    file.println("Time_ms,Voltage_V,Current_A");
    file.println("1000,52.40,-12.50");
    file.println("2000,52.35,-12.48");
    file.close();
    Serial.println("[PASS] Data written and closed.");
  } else {
    Serial.println("[FAIL] Could not create/open /test.txt for writing.");
    return;
  }

  // 2. READ TEST
  Serial.println("Reading data back from /test.txt:");
  Serial.println("--------------------------------");
  file = SD.open("/test.txt", FILE_READ);
  if (file) {
    while (file.available()) {
      Serial.write(file.read());
    }
    file.close();
    Serial.println("--------------------------------");
    Serial.println("[PASS] Read test complete.");
  } else {
    Serial.println("[FAIL] Could not open /test.txt for reading.");
  }
}

void loop() {
  // Nothing in loop for single-run test
}
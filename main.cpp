// ============================================================
//  Portable structure:
//    - Neeche ka core (blink, serial) HAR board pe chalta hai
//    - Chip-specific cheezein #ifdef ke peeche hain
//    - LED_PIN / LED_ACTIVE_LOW platformio.ini se aate hain
// ============================================================

#include <Arduino.h>

#if defined(BOARD_ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(BOARD_ESP32)
  #include <WiFi.h>
#endif

// ---------- board-agnostic LED helper ----------
static inline void ledWrite(bool on) {
#if LED_ACTIVE_LOW
  digitalWrite(LED_PIN, on ? LOW : HIGH);
#else
  digitalWrite(LED_PIN, on ? HIGH : LOW);
#endif
}

// ---------- chip info: har family ka apna API ----------
static void printChipInfo() {
#if defined(BOARD_ESP8266)
  Serial.print(F("Chip     : ESP8266 0x"));
  Serial.println(ESP.getChipId(), HEX);
  Serial.print(F("Flash KB : "));
  Serial.println(ESP.getFlashChipRealSize() / 1024);
  Serial.print(F("Free RAM : "));
  Serial.println(ESP.getFreeHeap());

#elif defined(BOARD_ESP32)
  Serial.print(F("Chip     : "));
  Serial.println(ESP.getChipModel());
  Serial.print(F("Cores    : "));
  Serial.println(ESP.getChipCores());
  Serial.print(F("Free RAM : "));
  Serial.println(ESP.getFreeHeap());

#else
  Serial.println(F("Chip     : AVR / generic"));
#endif
}

// ---------- WiFi scan: sirf WiFi wale chips pe ----------
static void scanWiFi() {
#if defined(BOARD_ESP8266) || defined(BOARD_ESP32)
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);

  Serial.println(F("\nScanning..."));
  int n = WiFi.scanNetworks();

  if (n <= 0) {
    Serial.println(F("Koi network nahi mila"));
    return;
  }

  Serial.print(n);
  Serial.println(F(" networks mile:"));
  for (int i = 0; i < n; i++) {
    Serial.print(F("  "));
    Serial.print(i + 1);
    Serial.print(F(") "));
    Serial.print(WiFi.SSID(i));
    Serial.print(F("  "));
    Serial.print(WiFi.RSSI(i));
    Serial.println(F(" dBm"));
    delay(10);
  }
#else
  Serial.println(F("\nIs board pe WiFi nahi hai"));
#endif
}

void setup() {
  Serial.begin(SERIAL_BAUD);
  delay(500);

  pinMode(LED_PIN, OUTPUT);
  ledWrite(false);

  Serial.println();
  Serial.println(F("=== Board zinda hai ==="));
  printChipInfo();
  scanWiFi();
  Serial.println();
}

void loop() {
  ledWrite(true);
  delay(200);
  ledWrite(false);
  delay(800);
}

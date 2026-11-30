// Lesson 3 — Wi-Fi web server.
// Joins your Wi-Fi, prints its IP address on Serial, then answers web
// requests: open http://<that-ip>/ in a browser on the same Wi-Fi.

#include <ESP8266WiFi.h>        // connect to Wi-Fi
#include <ESP8266WebServer.h>   // small web server
#include "secrets.h"            // WIFI_SSID, WIFI_PASS (gitignored; see secrets.example.h)

ESP8266WebServer server(80);    // listen on port 80 (normal http://)

// Runs when a browser opens "/".
void handleRoot() {
  server.send(200, "text/plain", "hello from my ESP8266");
}

void setup() {
  Serial.begin(115200);              // same speed as monitor_speed in platformio.ini
  pinMode(LED_PIN, OUTPUT);

  WiFi.mode(WIFI_STA);               // station mode: join your router
  WiFi.begin(WIFI_SSID, WIFI_PASS);  // start connecting (takes a few seconds)

  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    digitalWrite(LED_PIN, LOW);      // blink while waiting (LED is active-low)
    delay(250);
    digitalWrite(LED_PIN, HIGH);
    delay(250);                      // delay() also lets the Wi-Fi stack run
    Serial.print(".");
  }
  digitalWrite(LED_PIN, LOW);        // LED stays on = connected

  Serial.println();
  Serial.print("Connected. Open http://");
  Serial.print(WiFi.localIP());
  Serial.println("/");

  server.on("/", handleRoot);        // route: "/" -> handleRoot()
  server.begin();
}

void loop() {
  server.handleClient();             // answer any waiting browser request
}

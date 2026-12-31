#include "wifi_setup.hpp"

#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <esp_log.h>

namespace photodrive::wifi_setup {
namespace {

constexpr const char *kTag = "wifi_setup";  // also the name of our storage in flash
constexpr const char *kSetupSsid = "photodrive-setup";
constexpr uint32_t kMaxSaved = 5;
constexpr uint32_t kAttemptMs = 15'000;
constexpr uint32_t kPageMs = 300'000;  // then restart: the known network may be back after a power cut

constexpr const char *kPage = R"html(<!doctype html>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width">
<title>photodrive WiFi</title>
<style>
body { font: 18px sans-serif; max-width: 22em; margin: 2em auto; padding: 0 1em; }
select, input, button { font: inherit; width: 100%; box-sizing: border-box; padding: .6em; margin: .3em 0 1em; }
</style>
<h1>photodrive WiFi</h1>
<p>%MESSAGE%</p>
<form method="post" action="/save">
<label>Network <select name="ssid" required>%NETWORKS%</select></label>
<label>Password <input name="pass" type="password" maxlength="63"></label>
<button>Connect</button>
</form>
<a href="/?search=1">Search again</a>)html";

String g_networks;  // the networks in reach, as <option> lines

// Network names come from strangers' routers: they must not become HTML on our page.
String escaped(String text) {
  text.replace("&", "&amp;");
  text.replace("<", "&lt;");
  text.replace("\"", "&quot;");
  return text;
}

// Fills g_networks, strongest first. Takes a few seconds and disturbs the setup WiFi meanwhile.
void search() {
  g_networks = "";
  const int count = WiFi.scanNetworks();
  for (int i = 0; i < count; ++i) {
    const String name = escaped(WiFi.SSID(i));
    const String option = "<option value=\"" + name + "\">" + name + "</option>";
    if (g_networks.indexOf(option) < 0) g_networks += option;
  }
}

String page(const String &message) {
  String html = kPage;
  html.replace("%MESSAGE%", message);
  html.replace("%NETWORKS%", g_networks);
  return html;
}

void save(const String &ssid, const String &pass) {
  Preferences saved;
  saved.begin(kTag);
  const uint32_t count = saved.getUInt("count");
  const String slot(count % kMaxSaved);  // a sixth network replaces the oldest
  saved.putString(("ssid" + slot).c_str(), ssid);
  saved.putString(("pass" + slot).c_str(), pass);
  saved.putUInt("count", count + 1);
}

// Runs until a network was saved or the time is up, then restarts the board.
void runPage() {
  search();
  WiFi.softAP(kSetupSsid);
  ESP_LOGW(kTag, "No known WiFi. Join \"%s\", then open http://192.168.4.1/", kSetupSsid);

  // Phones and computers test the internet right after joining. The DNS server sends every such test to
  // us and the redirect shows them that there is a page to open.
  static DNSServer dns;
  dns.start();
  static WebServer web(80);
  web.onNotFound([] {
    web.sendHeader("Location", "http://192.168.4.1/");
    web.send(302, "text/plain", "WiFi setup");
  });
  web.on("/", [] {
    if (web.hasArg("search")) search();
    web.send(200, "text/html", page(""));
  });
  web.on("/save", HTTP_POST, [] {
    const String ssid = web.arg("ssid");
    const String pass = web.arg("pass");
    WiFi.begin(ssid.c_str(), pass.c_str());
    // Not waitForConnectResult(): after a failed attempt it returns the old result at once.
    for (const uint32_t start = millis(); WiFi.status() != WL_CONNECTED && millis() - start < kAttemptMs;) delay(100);
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.disconnect();
      web.send(200, "text/html", page("Could not connect to " + escaped(ssid) + ". Is the password right?"));
      return;
    }
    save(ssid, pass);
    web.send(200, "text/plain", "Connected. photodrive: http://" + WiFi.localIP().toString() + "/");
    delay(2000);  // let the answer go out
    ESP.restart();
  });
  web.begin();

  for (const uint32_t start = millis(); millis() - start < kPageMs; delay(5)) web.handleClient();
  ESP.restart();
}

}  // namespace

void connect(const char *ssid, const char *pass, uint32_t timeout_ms) {
  WiFiMulti known;
  Preferences saved;
  saved.begin(kTag);
  const uint32_t count = saved.getUInt("count");
  for (uint32_t i = 1; i <= count && i <= kMaxSaved; ++i) {  // newest first, in case a password was changed
    const String slot((count - i) % kMaxSaved);
    known.addAP(saved.getString(("ssid" + slot).c_str()).c_str(), saved.getString(("pass" + slot).c_str()).c_str());
  }
  known.addAP(ssid, pass);

  for (const uint32_t start = millis(); millis() - start < timeout_ms; delay(500)) {
    if (known.run(kAttemptMs) == WL_CONNECTED) return;
    WiFi.disconnect();  // the radio cannot search again while it is still trying to connect
  }
  runPage();
}

}  // namespace photodrive::wifi_setup

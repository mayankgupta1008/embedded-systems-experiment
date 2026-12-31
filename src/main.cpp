// photodrive: ESP32-S3 + microSD WiFi photo drive (WebDAV + optional Tailscale).
// Never formats the SD card (storage::kSdFormatIfEmpty == false).
#include <Arduino.h>

#include "network_vpn.hpp"
#include "secrets.hpp"  // WIFI_SSID, WIFI_PASS (+ optional TS_AUTHKEY) — gitignored
#include "storage_sd.hpp"
#include "webdav_server.hpp"

namespace {

photodrive::storage::SdStorage g_storage;
photodrive::network::NetworkVpn g_network;
photodrive::webdav::WebDavServer g_webdav(g_storage);

}  // namespace

void setup() {
  Serial.begin(115200);

  g_storage.mount();

  photodrive::network::NetworkConfig net_cfg;
  net_cfg.wifi_ssid = WIFI_SSID;
  net_cfg.wifi_pass = WIFI_PASS;
#ifdef TS_AUTHKEY
  net_cfg.tailscale_auth_key = TS_AUTHKEY;
#endif

  g_network.start(net_cfg);
  g_webdav.start(DRIVE_USER, DRIVE_PASS);
}

void loop() {
  delay(1000);
  g_network.poll();
}

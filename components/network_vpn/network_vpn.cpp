#include "network_vpn.hpp"

#include <ctime>

#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_log.h>
#include <microlink.h>

#include "wifi_setup.hpp"

namespace photodrive::network {
namespace {

constexpr const char *kTag = "network_vpn";
constexpr uint32_t kOfflineRestartMs = 120'000;

}  // namespace

bool NetworkVpn::start(const NetworkConfig &cfg) {
  if (cfg.wifi_ssid == nullptr || cfg.wifi_pass == nullptr) {
    ESP_LOGE(kTag, "Missing WiFi credentials");
    return false;
  }

  // Must precede WiFi.mode() so Arduino 3.x preserves sdkconfig WiFi buffer counts.
  WiFi.useStaticBuffers(true);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  wifi_setup::connect(cfg.wifi_ssid, cfg.wifi_pass, cfg.wifi_timeout_ms);  // returns only when connected
  ESP_LOGI(kTag, "IP %s", WiFi.localIP().toString().c_str());

  configTime(cfg.gmt_offset_sec, cfg.daylight_offset_sec, cfg.ntp_server);
  if (cfg.hostname != nullptr) {
    if (!MDNS.begin(cfg.hostname)) {
      ESP_LOGW(kTag, "mDNS init failed for %s.local", cfg.hostname);
    } else {
      ESP_LOGI(kTag, "WebDAV ready: http://%s.local/", cfg.hostname);
    }
  }

  if (cfg.tailscale_auth_key != nullptr && cfg.tailscale_auth_key[0] != '\0') {
    microlink_config_t mc = {};
    mc.auth_key = cfg.tailscale_auth_key;
    mc.device_name = cfg.hostname;
    ml_ = microlink_init(&mc);
    if (ml_ == nullptr || microlink_start(ml_) != ESP_OK) {
      ESP_LOGW(kTag, "Tailscale (MicroLink) start failed");
    }
  }

  return true;
}

void NetworkVpn::poll() {
  // Carried to another place? Start over: known networks first, then the setup page.
  if (isWifiConnected()) last_online_ms_ = millis();
  if (millis() - last_online_ms_ > kOfflineRestartMs) ESP.restart();

  if (ml_ == nullptr) return;
  const uint32_t ip = microlink_is_connected(ml_) ? microlink_get_vpn_ip(ml_) : 0;
  if (ip != last_vpn_ip_) {
    if (ip != 0) {
      char ip_str[16] = {};
      microlink_ip_to_str(ip, ip_str);
      ESP_LOGI(kTag, "Tailscale connected: http://%s/", ip_str);
    }
    last_vpn_ip_ = ip;
  }
}

bool NetworkVpn::isWifiConnected() const { return WiFi.status() == WL_CONNECTED; }

bool NetworkVpn::isVpnConnected() const {
  return ml_ != nullptr && microlink_is_connected(ml_);
}

}  // namespace photodrive::network

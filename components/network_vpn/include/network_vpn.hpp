#pragma once

#include <cstdint>

struct microlink_s;

namespace photodrive::network {

struct NetworkConfig {
  const char *wifi_ssid = nullptr;
  const char *wifi_pass = nullptr;
  const char *tailscale_auth_key = nullptr;  // Optional; nullptr disables MicroLink
  const char *hostname = "photodrive";
  const char *ntp_server = "pool.ntp.org";
  long gmt_offset_sec = 19800;  // IST (UTC+5:30)
  int daylight_offset_sec = 0;
  uint32_t wifi_timeout_ms = 30'000;  // then the WiFi setup page opens
};

/// Manages Wi-Fi station mode, SNTP time sync, mDNS, and optional Tailscale (MicroLink).
class NetworkVpn {
 public:
  NetworkVpn() = default;
  ~NetworkVpn() = default;

  NetworkVpn(const NetworkVpn &) = delete;
  NetworkVpn &operator=(const NetworkVpn &) = delete;

  bool start(const NetworkConfig &cfg);
  void poll();

  bool isWifiConnected() const;
  bool isVpnConnected() const;

 private:
  microlink_s *ml_ = nullptr;
  uint32_t last_vpn_ip_ = 0;
  uint32_t last_online_ms_ = 0;
};

}  // namespace photodrive::network

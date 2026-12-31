// Template: copy this file to include/secrets.h and put your real values there.
// include/secrets.h is in .gitignore, so it never reaches GitHub.
#pragma once

#define WIFI_SSID "your-wifi-name"  // 2.4 GHz network: the ESP32-S3 has no 5 GHz radio
#define WIFI_PASS "your-wifi-password"
#define TS_AUTHKEY "tskey-auth-..."
#define DRIVE_USER "your-username"
#define DRIVE_PASS "your-password"

// Optional: Tailscale auth key (login.tailscale.com/admin/settings/keys). When defined, the
// device joins your tailnet and the same server is reachable on its 100.x.y.z address.
// #define TS_AUTHKEY "tskey-auth-..."

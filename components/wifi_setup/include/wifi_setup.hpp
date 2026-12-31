#pragma once

#include <cstdint>

namespace photodrive::wifi_setup {

/// Joins the strongest known network: ssid/pass, or one of the last 5 saved on the setup page.
/// If none works within timeout_ms, opens the WiFi "photodrive-setup" (no password) with that page and
/// restarts after a network was saved. Returns only when connected.
void connect(const char *ssid, const char *pass, uint32_t timeout_ms);

}  // namespace photodrive::wifi_setup

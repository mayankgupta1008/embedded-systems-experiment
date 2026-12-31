# CLAUDE.md

photodrive: ESP32-S3 + microSD WiFi photo drive (WebDAV server). Layout follows the most common PlatformIO
convention: `platformio.ini` at the repo root (as in WLED, Tasmota, meshtastic/firmware, OpenMQTTGateway), with
extra top-level folders for the non-firmware parts. Evidence: docs/decisions.md.

## Layout
- `platformio.ini`, `src/`, `components/`, `include/`: PlatformIO project. pioarduino platform 55.03.313 = Arduino core 3.3.13 on
  ESP-IDF 5.5.6, built hybrid (`framework = arduino, espidf`), so all of ESP-IDF compiles from source (slow cold build).
  `src/main.cpp` is the thin application entry point; `components/` contains the ESP-IDF components
  `storage_sd`, `webdav_server`, `network_vpn`, and `wifi_setup`, each with its own public headers and CMake dependencies.
- `CMakeLists.txt`, `sdkconfig.defaults`, `dependencies.lock`, `default_16MB.csv`: ESP-IDF side of the hybrid build.
  PlatformIO reads them from the project root, so they stay here.
- `tools/` host-side Python: `dav_test.py` (stdlib only), `serial_tail.py` (needs pyserial).
- `docs/` `hardware.md` (board, pins, measured speeds), `decisions.md` (what was chosen, and why).
- `.github/workflows/firmware.yml` CI build (PlatformIO's official recipe).

## Commands
- `pio run` build, `pio run -t upload` flash, `pio device monitor` serial (or `make build|flash|monitor`).
- Flash and serial use the board's native "USB" port (USB CDC on boot), not the CH340 "UART" port.

## Firmware notes
- sdkconfig: edit `sdkconfig.defaults` only. `sdkconfig.s3pro` is generated and ignored; delete it to re-apply the defaults.
- `dependencies.lock` is tracked (pins ESP-IDF components); `managed_components/` is downloaded and ignored.
- Call `WiFi.useStaticBuffers(true)` before `WiFi.mode()`. Otherwise Arduino 3.x overrides the sdkconfig WiFi buffer
  counts (measured: PUT 175 -> 862 KB/s).

## Rules
- Never format the SD card and never add code that formats it (`format_if_empty=false` stays). Formatting is the
  user's decision only: say when it looks needed, then stop.
- Secrets live in `include/secrets.h` (gitignored). Never print, log or commit WIFI_PASS or TS_AUTHKEY; mask
  `tskey-auth-*` in captured serial logs.
- Remote access is Tailscale (MicroLink). Never suggest router port forwarding.
- Prove changes: `pio run` must pass; after server changes run `make dav-test` against the device.
- No Docker for firmware work: flashing needs USB, which Docker Desktop on macOS cannot pass through
  (see docs/decisions.md).

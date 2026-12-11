# Decisions

Short log: what was chosen, and why. Newest last.

1. **pioarduino, hybrid `arduino, espidf` build.** MicroLink (Tailscale) needs ESP-IDF 5.3+ as a component, and
   the hybrid build lets `sdkconfig.defaults` tune WiFi/TCP buffers. Cost: slow cold builds.
2. **WebDAV on ESP-IDF `esp_http_server`.** Standard clients work (PhotoSync, curl, Finder read-only); big recv
   chunks. Files go through FatFs directly, so a folder listing is one pass.
3. **`WiFi.useStaticBuffers(true)`.** Arduino 3.x otherwise overrides the sdkconfig WiFi buffer counts; upload
   went from 175 to 862 KB/s.
4. **Never format the SD card in firmware** (`format_if_empty=false`). Formatting is the owner's decision only.
5. **Secrets in a gitignored header** (`include/secrets.h`, template `include/secrets.example.h`).
6. **Remote access = Tailscale via MicroLink, optional.** No port forwarding (CGNAT, security).
7. **Repo layout = PlatformIO project at the repo root, plus top-level `tools/`, `docs/`, `software/`** (Dec 2026).
   GitHub code search (through the GitHub MCP server, 11 Dec 2026): 42,944 `platformio.ini` files sit at a repo root,
   12,048 inside a top-level `firmware/` folder (149,248 in total). wled/WLED, arendst/Tasmota, meshtastic/firmware
   and 1technophile/OpenMQTTGateway all keep `platformio.ini` at the root with `tools/` (and `docs/`) beside it.
   A `firmware/` subfolder layout was tried first and reverted: it is less common, and pioarduino only detects a
   `platformio.ini` at the root of an opened folder.
8. **No Docker for firmware work** (Dec 2026). Docker Desktop has no direct USB passthrough
   (docs.docker.com/desktop/troubleshoot-and-support/faqs/general/), and Espressif's IDF Docker image docs say
   USB passthrough works only on Linux hosts. PlatformIO's official CI recipe needs no Docker
   (docs.piolabs.com/guides/ci/github-actions). Revisit for a companion-app backend or Linux teammates.
9. **ESP-IDF components for firmware modules** (Dec 2026). `src/main.cpp` remains the thin application entry point;
   `components/storage_sd`, `components/webdav_server`, and `components/network_vpn` each own their `.cpp`, public
   headers under `include/`, `CMakeLists.txt`, and declared dependencies. This matches ESP-IDF's component model and
   creates build boundaries without changing runtime behavior.

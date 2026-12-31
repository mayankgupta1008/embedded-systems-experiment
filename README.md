# photodrive

Apna WiFi photo drive: ESP32-S3 + microSD card. Phone/laptop se photos WiFi pe upload (WebDAV),
aur optional Tailscale se ghar ke bahar se bhi. Firmware khud ka hai: Arduino core 3.3 on ESP-IDF 5.5
([pioarduino](https://github.com/pioarduino/platform-espressif32)), PlatformIO se build.

## Folder structure

Sabse common PlatformIO tareeka: `platformio.ini` repo root pe (WLED, Tasmota, meshtastic/firmware, OpenMQTTGateway
sab aise hi), aur firmware ke alawa cheezon ke liye alag top-level folders. Proof: `docs/decisions.md`.

| Path | Kya hai |
| --- | --- |
| `platformio.ini` | Board, framework, build flags |
| `src/` | Application entry point (`main.cpp`) and its CMake registration |
| `components/` | ESP-IDF components: `storage_sd`, `webdav_server`, `network_vpn`, and `wifi_setup`; each owns its source, public headers, CMake file, and dependencies |
| `include/` | Headers. `secrets.example.h` template hai; asli `secrets.h` gitignored |
| `CMakeLists.txt`, `sdkconfig.defaults`, `dependencies.lock`, `default_16MB.csv` | Hybrid Arduino + ESP-IDF build ki files. PlatformIO inhe project root se padhta hai |
| `tools/` | Host scripts: `dav_test.py` (WebDAV checks), `serial_tail.py` (serial log, board reset nahi hota) |
| `docs/` | `hardware.md` (board, pins, speeds), `decisions.md` (kya kyun choose kiya) |
| `Makefile` | Shortcuts (`make help`) |
| `.github/workflows/firmware.yml` | CI: har push/PR pe build (PlatformIO ka official recipe) |

Build apne aap banata hai (git mein nahi jaate): `.pio/`, `managed_components/`, `sdkconfig.s3pro`.
`sdkconfig.defaults` badla par asar nahi dikha? `sdkconfig.s3pro` delete karke dobara build karo.

## Setup (ek baar)

```bash
pipx install platformio                           # ya: pip install --user platformio
cp include/secrets.example.h include/secrets.h    # WIFI_SSID / WIFI_PASS (+ optional TS_AUTHKEY) daalo
```

`include/secrets.h` `.gitignore` mein hai, GitHub pe kabhi nahi jaati. WiFi 2.4 GHz wala hona chahiye.

## Roz ka kaam

```bash
pio run -t upload       # build + flash (= make flash; pehla build slow: poora ESP-IDF compile hota hai)
pio device monitor      # serial log (= make monitor): board ka "USB" port, "UART" wala nahi
make dav-test           # device pe WebDAV checks (HOST=photodrive.local)
make help               # saare shortcuts
```

## Use

Browser: `http://photodrive.local/` → folder listing.

```bash
curl -T photo.jpg http://photodrive.local/PhotoDrive/photo.jpg           # upload
curl -X PROPFIND -H "Depth: 1" http://photodrive.local/PhotoDrive/       # list (WebDAV XML)
curl -X MKCOL http://photodrive.local/Trip                               # naya folder
curl -X DELETE http://photodrive.local/PhotoDrive/photo.jpg              # delete
```

macOS Finder (Go → Connect to Server → `http://photodrive.local/`) read-only mount karta hai.
Login: `DRIVE_USER` / `DRIVE_PASS` (`include/secrets.hpp`). HTTP hai, encrypted nahi: bahar sirf Tailscale se kholo.

**Nayi jagah ka WiFi (bina flash ke):** koi pehchaana WiFi na mile to board `photodrive-setup` naam ka open WiFi kholta
hai. Phone se judo, page apne aap khulta hai (na khule to `http://192.168.4.1/`). WiFi chuno, password daalo; last 5 yaad rehte hain.

**Tailscale (optional):** `include/secrets.h` mein `TS_AUTHKEY` daalo. Device tailnet join karta hai
([MicroLink](https://github.com/CamM2325/microlink), beta) aur wahi server `http://<100.x.y.z>/` pe milta hai.
Address serial log mein print hota hai.

## Editor

VS Code / Antigravity IDE: [pioarduino IDE](https://open-vsx.org/extension/pioarduino/pioarduino-ide) extension,
IntelliSense engine `clangd`. Repo folder hi kholo (root mein `platformio.ini` hai).
CMake Tools extension "Select a Kit" puche to Esc: firmware PlatformIO build karta hai, CMake Tools nahi.

## Docker?

Zaroori nahi. Flash/monitor USB se hota hai aur Docker Desktop (Mac) USB device container ko seedha nahi deta;
CI bhi bina Docker ke chalta hai. Details + links: `docs/decisions.md`.

## Naye project ke liye template

Copy karo: `platformio.ini`, `src/`, `components/`, `include/secrets.example.h`, `.gitignore`, `.gitattributes`,
`.vscode/extensions.json`, `.github/`, `Makefile`, `CLAUDE.md`, `README.md`, aur zaroorat ho to `tools/`, `docs/`.
ESP-IDF hybrid build na ho to `CMakeLists.txt`, `sdkconfig.defaults`, `dependencies.lock`, partition CSV nahi chahiye.

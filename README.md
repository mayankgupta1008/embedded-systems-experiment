# photodrive

Apna WiFi photo drive: ESP32-S3 + microSD card. Phone/laptop se photos WiFi pe upload (WebDAV),
aur optional Tailscale se ghar ke bahar se bhi. Firmware khud ka hai: Arduino core 3.3 on ESP-IDF 5.5
([pioarduino](https://github.com/pioarduino/platform-espressif32)), PlatformIO se build.

## Hardware

- Edgehax S3-PRO (ESP32-S3 N16R8: 16MB flash, 8MB PSRAM), onboard microSD slot (SPI: CS 10, MOSI 11, SCK 12, MISO 13)
- FAT32 microSD card. Firmware card ko kabhi format nahi karta.
- Power: USB charger ya power bank

## Setup (ek baar)

```bash
pipx install platformio                           # ya: pip install --user platformio
cp include/secrets.example.h include/secrets.h    # WIFI_SSID / WIFI_PASS (+ optional TS_AUTHKEY) daalo
```

`include/secrets.h` `.gitignore` mein hai, GitHub pe kabhi nahi jaati. WiFi 2.4 GHz wala hona chahiye.

## Roz ka kaam

```bash
pio run -t upload       # build + flash (pehla build ~13 min: poora ESP-IDF compile hota hai)
pio device monitor      # serial log: board ka "USB" port, "UART" wala nahi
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
Abhi password nahi hai: sirf ghar ke WiFi pe use karo.

**Tailscale (optional):** `include/secrets.h` mein `TS_AUTHKEY` daalo. Device tailnet join karta hai
([MicroLink](https://github.com/CamM2325/microlink), beta) aur wahi server `http://<100.x.y.z>/` pe milta hai.
Address serial log mein print hota hai.

## Files

| File | Kya hai |
| --- | --- |
| `platformio.ini` | Board, framework, build flags |
| `sdkconfig.defaults` | ESP-IDF settings (WiFi/TCP buffers, PSRAM, long file names). Settings yahin badlo |
| `src/main.cpp` | Poora firmware (WebDAV server) |
| `src/idf_component.yml` | ESP-IDF components (MicroLink) |
| `dependencies.lock` | Component versions pinned |
| `default_16MB.csv` | Flash partition table |

Build apne aap banata hai (git mein nahi jaate): `.pio/`, `managed_components/`, `sdkconfig.s3pro`.
`sdkconfig.defaults` badla par asar nahi dikha? `sdkconfig.s3pro` delete karke dobara build karo.

## Editor

VS Code / Antigravity IDE: [pioarduino IDE](https://open-vsx.org/extension/pioarduino/pioarduino-ide)
extension, IntelliSense engine `clangd`. Repo folder hi kholo (root mein `platformio.ini` hai).

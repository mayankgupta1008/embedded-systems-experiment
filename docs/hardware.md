# Hardware

## Parts
| Part | Notes |
| --- | --- |
| Edgehax S3-PRO (sold by Robu as "ESP32 S3 Devkit N16R8") | ESP32-S3-WROOM-1 N16R8: 16MB quad flash + 8MB octal PSRAM. WiFi 2.4 GHz only |
| microSD card | FAT32. The firmware never formats it |
| USB-C data cable | Into the board's "USB" port (native USB: flash + serial), not "UART" (CH340) |
| Power | USB charger or power bank |

## Pins
| Function | GPIO |
| --- | --- |
| microSD CS | 10 |
| microSD MOSI | 11 |
| microSD SCK | 12 |
| microSD MISO | 13 |
| Onboard LEDs | 40 orange, 41 white, 42 green |
| Reserved by octal PSRAM | 33-37 |

## Measured (Dec 2026)
| Path | Speed |
| --- | --- |
| SD write over SPI @ 20 MHz | ~1.65 MB/s |
| SD read over SPI @ 20 MHz | ~1.36 MB/s |
| WiFi WebDAV PUT, 20 MB | ~862 KB/s (with `WiFi.useStaticBuffers(true)`) |
| WiFi WebDAV GET | ~1079 KB/s |

# embedded-systems-experiment

Portable firmware playground. Same repo, same commands on Windows, macOS, Linux.
Board pick karna = `platformio.ini` mein ek line.

## Setup (ek baar)

PlatformIO khud apne compiler, toolchain aur python venv le aata hai, isliye
host pe iske alawa kuch install nahi karna:

```bash
pipx install platformio     # ya: pip install --user platformio
pio --version
```

### Per-OS ek-baar ka jhanjhat

Yeh repo se theek nahi ho sakta — USB-TTL adapter OS-level cheez hai:

- **Windows / purana macOS** — adapter ka driver install karo (CH340 ya CP2102,
  jo bhi chip ho). Driver ke bina port hi nahi dikhega.
- **macOS (naya)** — kuch nahi karna, CH340/CP2102 built-in hai.
- **Linux** — port dikhega par permission denied aayega. Neeche wala block ek
  baar chalao, phir logout-login.

```bash
curl -fsSL https://raw.githubusercontent.com/platformio/platformio-core/master/platformio/assets/system/99-platformio-udev.rules \
  | sudo tee /etc/udev/rules.d/99-platformio-udev.rules
sudo udevadm control --reload-rules && sudo udevadm trigger
sudo usermod -aG dialout,plugdev "$USER"
```

## Roz ka kaam

```bash
pio run                     # build (default_envs wala board)
pio run -t upload           # build + flash (port khud dhoondhta hai)
pio device monitor          # serial log, 115200
pio device list             # port dikhta nahi? yeh chalao
```

npm wrapper bhi hai agar chhote naam chahiye: `npm run build`, `npm run flash`,
`npm run monitor`.

## Board switch

`platformio.ini` ke top pe:

```ini
[platformio]
default_envs = esp01_usb
```

Available: `esp01_usb` `esp01_ota` `nodemcu` `esp32_dev` `uno`

Ek baar ke liye badalna hai to file chhedne ki zaroorat nahi:

```bash
pio run -e esp32_dev -t upload
```

## Naya board add karna

`platformio.ini` mein ek block paste karo, bas:

```ini
[env:mera_board]
platform = espressif32@6.9.0
board = <pio board id>          ; pio boards <search> se milega
build_flags =
    ${env.build_flags}
    -DBOARD_ESP32               ; ESP8266 / ESP32 / AVR - koi ek
    -DLED_PIN=2
    -DLED_ACTIVE_LOW=0
```

`src/main.cpp` ko chhune ki zaroorat nahi - wo `LED_PIN`, `LED_ACTIVE_LOW` aur
`BOARD_*` flags se hi chalta hai.

## ESP-01 flash karne ka jugaad

ESP-01 pe USB nahi hai. Chahiye USB-TTL adapter (CH340 / CP2102) **3.3V pe**:

| ESP-01 | Adapter |
| --- | --- |
| VCC | 3.3V (5V se chip mar jayega) |
| GND | GND |
| TX | RX |
| RX | TX |
| GPIO0 | GND — **sirf flash ke waqt** |

Sequence: GPIO0 ko GND se joda → power on → `pio run -t upload` → GPIO0 hatao →
power cycle → `pio device monitor`.

## OTA (WiFi se flash)

Pehla flash USB se hi hoga. Uske baad:

```bash
pio run -e esp01_ota -t upload --upload-port 192.168.1.50
```

## Docker (optional)

Clean-room build ke liye — CI jaisa, host ka pio version matter nahi karta.
Flash/monitor **iske through nahi hote**: Docker Desktop mac aur Windows pe USB
serial pass nahi karta.

```bash
npm run docker:up       # container khada karo
npm run docker:build    # saare envs compile - CI check
npm run docker:shell    # andar ghusna ho to
npm run docker:nuke     # cache tak saaf
```

Repo container mein read-only mount hota hai, build output named volume mein
jata hai — host tree pe koi file nahi likhi jati.

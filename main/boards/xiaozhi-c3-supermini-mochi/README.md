# Xiaozhi AI — ESP32-C3 Super Mini + 1.3" OLED (Mochi Eyes + Touch Sensor)

Custom board package for `78/xiaozhi-esp32` (ESP-IDF v6.1) with **Mochi-Bot animated eyes**, **TTP223 Touch Sensor gestures**, **20-minute countdown timer**, and **Flappy Bird mini-game**.

---

## 1. Touch Sensor Controls (TTP223 on `GPIO 7`)

| Gesture | Normal Mochi Mode | 20-Min Countdown Mode | Flappy Bird Mode |
|---|---|---|---|
| **1 Tap** | Switch to Listening Mode | Pause / Resume Timer | Jump / Flap (or Retry on Game Over) |
| **2 Taps** | Cycle through Mochi Emojis | Exit back to Mochi Mode | — |
| **3 Taps** | Start 20-Minute Countdown | Exit back to Mochi Mode | — |
| **Hold 3 sec** | Start Flappy Bird Game | Start Flappy Bird Game | Exit back to Mochi Mode |

---

## 2. Complete Wiring Table (ESP32-C3 Super Mini)

| Module | Module Pin | ESP32-C3 Super Mini Pin | Notes |
|---|---|---|---|
| **1.3" OLED (SH1106)** | VCC / GND | `3.3V` / `GND` | I2C Address `0x3C` |
| **1.3" OLED (SH1106)** | SDA / SCL | `GPIO 4` / `GPIO 5` | I2C Data / Clock |
| **TTP223 Touch Sensor** | VCC / GND | `3.3V` / `GND` | Active-HIGH output |
| **TTP223 Touch Sensor** | I/O (SIG) | `GPIO 7` | 1-tap / 2-tap / 3-tap / 3s-hold |
| **INMP441 (Mic)** | VDD / GND | `3.3V` / `GND` | Also tie `L/R` pin to `GND` |
| **INMP441 (Mic)** | SCK / WS | `GPIO 0` / `GPIO 1` | Shared with MAX98357A |
| **INMP441 (Mic)** | SD | `GPIO 3` | Mic Data In |
| **MAX98357A (Amp)** | VIN / GND | `5V` / `GND` | Use `5V` rail (not `3.3V`) |
| **MAX98357A (Amp)** | BCLK / LRC | `GPIO 0` / `GPIO 1` | Shared with INMP441 |
| **MAX98357A (Amp)** | DIN | `GPIO 6` | Speaker Data Out |
| **Speaker (4Ω–8Ω)** | `+` / `-` | MAX98357A `+` / `-` | Direct to amp output |
| **Onboard BOOT** | BOOT | `GPIO 9` | Wi-Fi setup at boot / Talk toggle |
| **Onboard LED** | Blue LED | `GPIO 8` | Built-in status LED |

---

## 3. Build `.bin` in 1 Click (GitHub Actions)

1. Fork [78/xiaozhi-esp32](https://github.com/78/xiaozhi-esp32) on GitHub.
2. Extract this ZIP and upload `main/` and `.github/` to your forked repo root.
3. Open **Actions** → **Build ESP32-C3 SuperMini Mochi Firmware** → **Run workflow**.
4. Download `xiaozhi-esp32-c3-supermini-mochi-bin` from **Artifacts** and flash `merged-binary.bin` at `0x0`:
   ```bash
   esptool.py --chip esp32c3 -b 460800 write_flash -z 0x0 merged-binary.bin
   ```

# ⌚ esp32-OpenWatch (`OPENWATCH.BIN`)

A clean, ready-to-use, pure **C11 + LVGL v9 (ESP-IDF v5.5+)** open-source smartwatch OS for the **Waveshare ESP32-S3-Touch-AMOLED-2.06** (`410×502`, CO5300 QSPI AMOLED, physical rounded corners `R ≈ 78 px`). Built so anyone who buys the board can flash or drag-and-drop and use it right away — works both as a standalone **Omni OS** app (`/APPS/OPENWATCH.BIN`) and as a direct ESP-IDF firmware.

> **Built With:** [Waveshare ESP32-S3-Touch-AMOLED-2.06 BSP](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-2.06), [LVGL v9](https://lvgl.io/), and compatible with **Omni OS** multi-firmware launcher.

![esp32-OpenWatch Banner](docs/preview_watch_banner.png)

![Core Apps & Offline Mini-Games](docs/preview_watch_apps.png)

---

## ✨ Features

- **12 Watchfaces + Live Visual Picker:** Long-press (`~2s`) on the watchface to browse visual previews and select your favorite face. Supports both **`24H`** and **`12H AM/PM`** formats.
- **Smooth 2-Tap Honeycomb App Launcher:** 12 app orbs with smooth drag/snap (no jittery gyro or real-time scaling), minimal app name pill, tap once to center, tap again to open.
- **Display Safe Zone Engineered (`R ≈ 78 px`):** Every screen strictly follows the hardware-verified safe zone documented in [`docs/display_safe_zone.md`](docs/display_safe_zone.md) — zero text or button clipping in all 4 curved corners.
- **Core Watch Utilities:**
  - **Calendar:** Sun–Sat layout, `1970–2099` month/year navigation, and one-tap **`Today`** button.
  - **Steps Activity (`QMI8658` IMU):** Configurable daily goal (`1,000–12,000`), automatic `00:00` midnight rollover, and **7-day history** saved on MicroSD.
  - **Clock Suite:** Alarm (with vibration motor `GPIO18`), Countdown Timer, and Stopwatch.
  - **Settings & Time Sync:** Manual RTC (`PCF85063`) time set, `24H / 12H` toggle, On-Demand Wi-Fi NTP Sync, and built-in **Web Config SoftAP** (`S3Watch-Setup` → `http://192.168.4.1` with on-screen QR code).
  - **Tools:** Weather (On-Demand Wi-Fi), Calculator, Flashlight, Gallery (MicroSD), Notifications, Power Menu, and experimental Music/PC Remote (`<companion_ip>:8765`).
- **4 Offline Mini-Games (with Atomic MicroSD Saves):**
  - **Puzzle Box 5×5** (Flow-connect puzzle), **Dino Runner**, **XO (vs AI)**, and **Pong** — saves high scores and mid-game resume state automatically.
- **Power & Smoothness First:** True-black `#000000` AMOLED UI, zero `shadow_width > 0` / real-time blur, On-Demand Wi-Fi only (never runs Wi-Fi + BLE concurrently), and vibration motor/amp pins cleanly held LOW in sleep.

---

## 📐 Hardware & Display Safe Zone

| Component | Spec |
|---|---|
| Board | **Waveshare ESP32-S3-Touch-AMOLED-2.06** (32MB Flash, 8MB Octal PSRAM) |
| Display | `410 × 502` CO5300 AMOLED via QSPI (`R ≈ 78 px` rounded corners) |
| Touch | FT3168 capacitive touch (`INT=GPIO38`, `RST=GPIO9`) |
| Sensors | `PCF85063` RTC, `QMI8658` 6-axis IMU, `AXP2101` PMU |
| Storage | MicroSD over SPI (`MOSI=1, SCK=2, MISO=3, CS=17`) |
| Haptics | Vibration Motor (`GPIO18`) |

See [`docs/display_safe_zone.md`](docs/display_safe_zone.md) for the exact pixel margins (`>=58px` L/R in top/bottom `64px` corner bands, `>=22px` top, `>=28px` bottom, `>=26px` L/R in middle body).

---

## 📦 Installation

### Option 1: Omni OS (No Compiling — Drag & Drop)
1. Copy [`releases/OPENWATCH.BIN`](releases/OPENWATCH.BIN) to `/APPS/OPENWATCH.BIN` on your watch's MicroSD card.
2. Launch **`OPENWATCH.BIN`** from Omni OS.
3. Open **Settings → Web Config** to connect your phone to Wi-Fi **`S3Watch-Setup`** and visit **`http://192.168.4.1`** (or scan the QR code on the watch) to set your Wi-Fi SSID/password, city, and sleep timeout.

> **⚠️ Important Note for Omni OS on 32MB Flash (`GD25Q256E`):** Ensure your Omni OS partition table keeps all OTA app slots strictly below `16 MB` (`< 0x1000000`) to prevent 24-bit SPI flash wraparound when flashing apps.

### Option 2: Build & Flash Directly (ESP-IDF v5.5+)
```bash
idf.py set-target esp32s3
idf.py build
idf.py -p COM5 flash
```

---

## 📝 Notes
- **Music / PC Remote** is an experimental screen that sends HTTP commands to `<companion_ip>:8765` (requires a local companion server on your PC).
- No Wi-Fi credentials or personal data are stored in this repository — all settings are configured on-device via NVS / Web Config AP.

## 📄 License

MIT License — see [LICENSE](LICENSE).

# HehkuBus

Remote control and telemetry for a factory-installed **Webasto Thermo Top V** (`Standheizer`, coding `0030012`) in a **2011 VW Caddy (PQ35)** using an **ESP32-C3 (external Wi-Fi antenna)**, a **LINTTL3 (`SIT1021T`)** W-Bus transceiver, and a **SIMCom SIM808 (`BK-808 v2`)** 2G GSM/GPRS module.

See [PLAN.md](PLAN.md) for the full hardware architecture, power budget, and installation roadmap.

---

## Features

- **W-Bus Direct Control (`2400 baud, 8E1`):** Starts Parking Heat (`0x21`), sends `0x44` keep-alives every 10s, reads battery voltage / coolant temp / flame (`0x50 0x05`), and detects external stop/lockout (`0x50 0x07`). Cabin blower fan is handled automatically by the Webasto ECU over `Komfort-CAN`.
- **Hybrid Connectivity:** Tries **Home Wi-Fi first** (`5s` timeout) and automatically falls back to **SIM808 2G PPPoS** with native ESP32 TLS 1.2/1.3 (`Arduino-ESP32 v3 / pioarduino`).
- **Home Assistant Integration ([`home_assistant/hehkubus_package.yaml`](home_assistant/hehkubus_package.yaml)):**
  - Zero-admin telemetry via Webhook `POST /api/webhook/<HA_WEBHOOK_ID>`
  - Non-admin command fetch via `GET /api/states/sensor.hehkubus_command`
  - Manual toggle, duration slider, check-in interval slider, and one-shot departure schedule
- **€0.00 Call Wake & Offline SMS Fallback:**
  - Whitelisted incoming call wakes ESP32-C3 from deep sleep via `SIM808 TXD` (`GPIO 5`), hangs up without answering, and immediately polls Home Assistant.
  - Whitelisted SMS commands work completely offline: `1 [min]` / `on [min]` / `start [min]`, `0` / `off` / `stop`, `s` / `status`, `p` / `ping`, `ha` / `sync`, `?` / `help`.
- **Low Standby Power:** Full soldered board draws **`0.015A / 0.210W @ 14V`** in deep sleep with live Call/SMS wake enabled.

---

## Hardware Pinout (`include/config.h`)

| Signal | ESP32-C3 Pin | Connects To | Notes |
| --- | --- | --- | --- |
| W-Bus TX | `GPIO 21` | `LINTTL3 TX` (via MOSFET shifter `TXI↔TXO`) | `UART1`, 2400 baud, 8E1 (straight-through `TX→TX`) |
| W-Bus RX | `GPIO 20` | `LINTTL3 RX` (via MOSFET shifter `TXI↔TXO`) | Straight-through `RX←RX`; do not use `RXI/RXO` divider channels |
| W-Bus Sleep | `GPIO 10` | `LINTTL3 SLP` (via MOSFET shifter `TXI↔TXO`) | Held `LOW` across deep sleep via `gpio_hold_en` |
| SIM808 RXD | `GPIO 6` | `BK-808 R (PIN5: RXD)` (direct) | `UART0`, 9600 baud, 8N1 (fixed via `AT+IPR=9600`) |
| SIM808 TXD / Wake | `GPIO 5` | `BK-808 T (PIN4: TXD)` (direct) | RTC GPIO (`0–5`), wakes ESP32-C3 from deep sleep on `RING` / SMS |
| SIM808 Sleep | `GPIO 3` | `BK-808 S (PIN0: SLEEP / DTR)` (direct) | Non-strapping pin held `LOW` (`AT+CSCLK=0`) so `TXD` wake stays active |
| Manual Trigger | `GPIO 4` | Optional switch → `GND` | `INPUT_PULLUP`: short to `GND` = Heat ON |
| Status LED | `GPIO 8` | Onboard blue LED | Active-HIGH: ON while heating, OFF when idle |
| Power Rails | — | 2-rail buck (`6.8–7.0V` → BK-808, `5.0V` → ESP32 & HV) | Inline `T2.5A` fuse on `+12V`; **unplug ESP32 5V JST before connecting USB-C** |

---

## Setup, Build & Test (PlatformIO)

1. **Configure local secrets (gitignored):**
   ```bash
   cp include/secrets.h.example include/secrets.h
   ```
   Edit `include/secrets.h` with your phone number, carrier APN, Wi-Fi credentials, Home Assistant URL, non-admin Bearer token, and random Webhook ID. Never commit `include/secrets.h`.

2. **Install Home Assistant package:**
   Copy [`home_assistant/hehkubus_package.yaml`](home_assistant/hehkubus_package.yaml) to `/config/packages/hehkubus.yaml`, set the matching `webhook_id`, and reload Home Assistant.

3. **Run unit tests & build/flash firmware:**
   ```bash
   # Run host-side unit tests (same as GitHub Actions CI)
   pio test -e native

   # Build and flash ESP32-C3 firmware
   pio run -e esp32-c3 -t upload
   pio device monitor
   ```

---

## USB Serial Bench Commands (`115200` baud)

- **W-Bus:** `ping` | `start [min]` | `stop` | `status` | `sim on|off`
- **SIM808:** `gsm` | `gsm init` | `gsm net` | `gsm sms [msg]` | `gsm sleep` | `gsm wake` | `gsm at <cmd>`
- **Hybrid / Power:** `wifi` | `wifi on|off` | `ha` | `sleep [sec]` | `help`
- **Persistent Config & OTA:** `cfg` | `set <key> <val>` | `cfg reset` | `portal` | `ota [main|test|force]`

---

## Persistent NVS Config, Setup Web Portal & Multi-Device Support

- All settings (`device_id`, Wi-Fi, Home Assistant URL/token/webhook, allowed phone, APN, default duration, `ota_channel`, `ota_url`) are stored in ESP32 **NVS (`Preferences`)** and **survive both USB reflashes and OTA updates**.
- **Multiple cars / Webastos:** Set a unique `device_id` per unit (default `hehkubus` → `sensor.hehkubus_command`) and a unique `webhook_id` per car in Home Assistant.
- **Setup AP Web Portal (`HehkuBus-Setup` @ `http://192.168.4.1`):**
  - Off by default during normal car operation — never starts accidentally.
  - **How to open:** Hold the setup button for **3 seconds at power-on/reset** (`GPIO 4` → `GND` on ESP32-C3; onboard **`0` / `BOOT`** button on ESP32-S2 Mini & LILYGO T-A7670E), or type `portal` over USB serial.
  - Includes **`Export hehkubus-config.json`** and **`Import JSON & Reboot`** for 5-second backup/cloning across devices, and auto-closes after **5 minutes** if unused.

---

## Wireless OTA Updates (GitLab Releases `main` / `test`)

- Uses a **4 MB dual-OTA partition table** (`partitions_ota.csv`: two `1.92 MB` app slots + `nvs` + `otadata`) with **automatic boot rollback** if a `test` build ever fails to boot.
- [`.gitlab-ci.yml`](.gitlab-ci.yml) runs Gitleaks secret checks, all native unit & simulated controller tests (`pio test -e native`), and publishes signed SHA-256 manifests (`manifest-<channel>-<board>.json`) + binaries to GitLab Generic Package Registry on `main` and `test`.
- **Wi-Fi only** (never downloads firmware over 2G). Trigger from Home Assistant (`input_select.hehkubus_ota_channel` + `input_boolean.hehkubus_ota_update`) or via serial `ota [main|test]`.

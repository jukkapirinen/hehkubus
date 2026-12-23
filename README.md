# HehkuBus

Remote control and telemetry for a factory-installed **Webasto Thermo Top V / VEVO** (`7N0 963 272 A`, `Standheizer`, VCDS coding `0030012` or `0031012`) in a **2011 VW Caddy (PQ35)** using an **ESP32-C3 (external Wi-Fi antenna)**, a **LINTTL3 (`SIT1021T`)** W-Bus transceiver, and a **SIMCom SIM808 (`BK-808 v2`)** 2G GSM/GPRS module.

See [PLAN.md](PLAN.md) for the full hardware architecture, power budget, and installation roadmap.

![HehkuBus Home Assistant Integration](assets/homeassistant.png)

---

## Features

- **W-Bus Direct Control (`2400 baud, 8E1`):** Starts Parking Heat (`0x21`), sends `0x44` keep-alives every 10s, reads battery voltage / coolant temp / flame (`0x50 0x05`), operating state (`0x50 0x07`), and Webasto fault codes (`0x56 0x01`), and detects external stop/lockout. Cabin blower fan is handled automatically by the Webasto ECU over `Komfort-CAN`.
  - **Configurable W-Bus Start Mode (`wbus_mode` in Setup AP Portal / `secrets.h` / serial):**
    - **`diag` (`0xF4`, default):** Works out-of-the-box with stock VW Module 18 coding **`0030012`** (zero fault codes; factory dash LED stays off, stop via Home Assistant, SMS `0`, or optional `GPIO 4` cabin button).
    - **`telestart` (`0x24`):** Enables full **Climatronic dash LED & dash Stop button** integration (pressing the dash button stops heating and syncs Home Assistant to `idle`). Requires VW Module 18 VCDS coding **`0031012`** (Telestart enabled). *Note:* Because no physical VW RF receiver is connected, Module 18 will log harmless Priority-6 fault **`02245 - Connection; RF Remote Control (004 - No Signal/Communication)`** (W-Bus `0x12`) — it does not affect heating or MFD operation and can safely be ignored (you can also enable **Ignore RF remote fault (0x12 / VCDS 02245)** in Home Assistant under **Settings → Devices & Services → HehkuBus → Configure** so the Fault sensor shows `OK` unless another fault occurs).
  - *Other W-Bus start commands (documented for reference, not currently used):* `0x20` Generic ON (`WBUS_CMD_ON`), `0x22` Summer Ventilation (cabin fan only), `0x23` Supplemental Heat (*Zuheizer*, engine-running boost). HehkuBus uses `0x21` (Parking Heating / *Standheizung*).
- **Hybrid Connectivity:** Tries **Home Wi-Fi first** (`5s` timeout) and automatically falls back to **SIM808 2G PPPoS** with native ESP32 TLS 1.2/1.3 (`Arduino-ESP32 v3 / pioarduino`).
- **Home Assistant Integration — HACS ([`custom_components/hehkubus/`](custom_components/hehkubus/)):**
  - Multi-device UI setup via Config Flow (auto-generated or custom `webhook_id`, deterministic `sensor.<device_id>_command`)
  - Zero-admin telemetry via Webhook `POST /api/webhook/<HA_WEBHOOK_ID>` (`local_only=False`)
  - Non-admin command fetch via `GET /api/states/sensor.<device_id>_command`
  - Manual toggle, duration slider, check-in interval slider, one-shot departure schedule, OTA channel selector, one-shot Wi-Fi OTA update trigger (auto-resets 15s after check-in), plus human-readable **Operating State** and **Fault** sensors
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
| Cabin Push-Button | `GPIO 4` | Optional momentary button → `GND` | `INPUT_PULLUP`: press toggles Heat ON (`heat_min`, default 30 min) or OFF (stops HA/SMS sessions too) |
| Status LED | `GPIO 8` | Onboard blue LED | Active-HIGH: ON while heating, OFF when idle |
| Power Rails | — | 2-rail buck (`6.8–7.0V` → BK-808, `5.0V` → ESP32 & HV) | Inline `T2.5A` fuse on `+12V`; **unplug ESP32 5V JST before connecting USB-C** |

---

## Setup, Build & Test (PlatformIO)

1. **Configure local secrets (gitignored):**
   ```bash
   cp include/secrets.h.example include/secrets.h
   ```
   Edit `include/secrets.h` with your phone number, carrier APN, Wi-Fi credentials, Home Assistant URL, non-admin Bearer token, and random Webhook ID. Never commit `include/secrets.h`.

2. **Install Home Assistant integration (HACS):**
   - In Home Assistant, open **HACS → Custom repositories**, add this repository URL with category **Integration**, install **HehkuBus**, and restart Home Assistant.
   - Go to **Settings → Devices & Services → Add Integration → HehkuBus**.
   - Enter your **Device Name**, **Device ID slug** (default `hehkubus`, lowercase `a-z0-9_`), and optional **Webhook ID** (leave blank to auto-generate).
   - Copy the generated `hehkubus-config.json` snippet (`device_id` + `ha_webhook`, also viewable later via **Configure** / Options Flow; redacted in Diagnostics) into the ESP32 `HehkuBus-Setup` portal.

3. **Run unit tests & build/flash firmware:**
   ```bash
   # Run host-side firmware & HA integration tests (same as GitHub Actions CI)
   pio test -e native
   pytest tests/test_hehkubus.py -v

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
- **Multiple cars / Webastos:** Set a unique `device_id` per unit (default `hehkubus` → `sensor.hehkubus_command`) and add each device via **Settings → Devices & Services → Add Integration → HehkuBus** in Home Assistant.
- **Setup AP Web Portal (`HehkuBus-Setup` @ `http://192.168.4.1`):**
  - Off by default during normal car operation — never starts accidentally.
  - **How to open:** Tap **`RST`** then hold the onboard **`BOOT`** button for **3 seconds** until the blue LED turns solid ON (`GPIO 9` on ESP32-C3; `GPIO 0` on ESP32-S2 Mini — or hold `GPIO 4` → `GND` on ESP32-C3), or type `portal` over USB serial.
  - Includes **`Export hehkubus-config.json`**, **`Import JSON & Reboot`**, and local **`.bin` firmware upload**, and auto-closes after **5 minutes** if unused.

---

## Wireless OTA Updates (GitHub Releases `main` / `test`)

- Uses a **4 MB dual-OTA partition table** (`partitions_ota.csv`: two `1.92 MB` app slots + `nvs` + `otadata`) with **automatic boot rollback** if a `test` build ever fails to boot.
- [`.github/workflows/ci.yml`](.github/workflows/ci.yml) runs Gitleaks secret checks, all native firmware & HACS unit tests (`pio test -e native` + `pytest`), and publishes SHA-256 manifests (`manifest-<channel>-<board>.json`) + binaries to GitHub Releases (`ota` tag) on `main` and `test`.
- **Wi-Fi only** (never downloads firmware over 2G). Trigger from Home Assistant (`select.<device_id>_ota_channel` + `switch.<device_id>_ota_update`) or via serial `ota [main|test]`.

---

## Versioning & Releases

Firmware and the HACS Home Assistant integration share a single SemVer version stored in [`VERSION`](VERSION) and [`custom_components/hehkubus/manifest.json`](custom_components/hehkubus/manifest.json) (enforced by CI and `pytest`):

- **Bump `Z` (`0.5.0` → `0.5.1`) — Compatible update:** Firmware-only or HACS-only fix/feature. You only need to update whichever side changed; firmware and HACS remain compatible across the same `0.Y.x` series.
- **Bump `Y` (`0.5.x` → `0.6.0`) — Breaking / protocol change:** Webhook JSON, command sensor attributes, or OTA manifest format changed — update **both** firmware and HACS together.

### Build & Release Channels
- **Local USB builds (`pio run`):** Automatically read `VERSION` via [`scripts/version.py`](scripts/version.py) → `0.5.0-local.<sha7>`.
- **Rolling branch builds (`main` / `test`):** CI builds `0.5.0-main.<sha7>` / `0.5.0-test.<sha7>` and publishes OTA binaries + manifests to the rolling **`ota`** GitHub Release (marked **pre-release** so HACS tracks only SemVer releases).
- **Tagged releases (`vX.Y.Z`):** Pushing a matching tag (e.g. `git tag v0.5.0 && git push --tags`) builds clean `0.5.0` firmware, publishes a GitHub Release `v0.5.0` (picked up automatically by **HACS**), and updates the `main` OTA manifest.

# HehkuBus

Remote control and telemetry for a factory-installed **Webasto Thermo Top V / VEVO** (`7N0 963 272 A`, `Standheizer`, VCDS coding `0030012` or `0031012`) in a **2011 VW Caddy (PQ35)** using an **ESP32-C3 (external Wi-Fi antenna)**, a **LINTTL3 (`SIT1021T`)** W-Bus transceiver, and a **SIMCom SIM808 (`BK-808 v2`)** 2G GSM/GPRS module.

See [PLAN.md](PLAN.md) for the full hardware architecture, power budget, and installation roadmap, and the companion [**hehkubus-hardware**](https://github.com/jukkapirinen/hehkubus-hardware/) repository ([Interactive 3D Enclosure Explorer](https://jukkapirinen.github.io/hehkubus-hardware/)) for parametric PETG/ABS/ASA 3D-printed enclosures, verified `.stl` downloads, and interactive T91 perfboard solder layouts.

![HehkuBus Home Assistant Integration](assets/homeassistant.png)

---

## Features

- **W-Bus Direct Control (`2400 baud, 8E1`):** Starts Parking Heat (`0x21`), sends `0x44` keep-alives every 10s, reads battery voltage / coolant temp / flame (`0x50 0x05`), operating state (`0x50 0x07`), and Webasto fault codes (`0x56 0x01`), and detects external stop/lockout. Cabin blower fan is handled automatically by the Webasto ECU over `Komfort-CAN`.
  - **Configurable W-Bus Start Mode (`wbus_mode` in Setup AP Portal / `secrets.h` / serial):**
    - **`diag` (`0xF4`, default):** Works out-of-the-box with stock VW Module 18 coding **`0030012`** (zero fault codes; factory dash LED stays off, stop via Home Assistant, SMS `0`, or optional `GPIO 4` cabin button).
    - **`telestart` (`0x24`):** Enables full **Climatronic dash LED & dash Stop button** integration (pressing the dash button stops heating and syncs Home Assistant to `idle`). Requires VW Module 18 VCDS coding **`0031012`** (Telestart enabled). *Note:* Because no physical VW RF receiver is connected, Module 18 will log harmless Priority-6 fault **`02245 - Connection; RF Remote Control (004 - No Signal/Communication)`** (W-Bus `0x12`) — it does not affect heating or MFD operation and can safely be ignored (you can also enable **Ignore RF remote fault (0x12 / VCDS 02245)** in Home Assistant under **Settings → Devices & Services → HehkuBus → Configure** so the Fault sensor shows `OK` unless another fault occurs).
    - **`t91_analog_hold` / `t91_analog_pulse` (Telestart T91 / T100HTM Analog):** For newer **LIN-bus Webasto heaters** (e.g. MQB VAG vehicles such as Golf VII / Octavia III and other cars equipped with a factory **Telestart T91 / T100HTM** receiver) where direct `2400 baud` W-Bus control is not available. Leaves the factory Telestart receiver connected (factory fob keeps working), switches fused `+12V` onto **T91 Pin 4** via an isolated optocoupler + P-channel MOSFET, and optionally reads **T91 Pin 3** (`+12V` running status) via a second optocoupler. *(Note: W-Bus coolant temp, `0x00..0x62` states, and `0x56` fault codes are not available on analog pins.)*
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

## Alternative Hardware: LILYGO T-Call-A7670 V1.0 (4G LTE / 2G)

> **3D-Printed Enclosures & Perfboard Layouts:** Ready-to-print parametric enclosures (6 verified watertight STL editions — from `ultra_thin_mini` to `universal`), component specs, and an interactive T91 perfboard solder visualizer live in [**jukkapirinen/hehkubus-hardware**](https://github.com/jukkapirinen/hehkubus-hardware/) ([3D Explorer](https://jukkapirinen.github.io/hehkubus-hardware/)).

Use `[env:t-call-a7670]` (`pio run -e t-call-a7670 -t upload`) for the **LILYGO T-Call-A7670 V1.0** (`ESP32-WROVER-E` + `SIMCom A7670E` 4G LTE-FDD / 2G GSM). It runs from a **single `5.0V` (~3A) buck converter** (no second `6.8V` rail needed), has a real `RI` wake pin (`GPIO 13` → `EXT0` deep-sleep wake with `AT+CSCLK=1`), and supports **both** W-Bus (`LINTTL3`) and T91/T100HTM analog wiring on separate fail-safe GPIOs:

| Signal | T-Call-A7670 V1.0 Pin | Connects To | Notes |
| --- | --- | --- | --- |
| Modem TX / RX | `GPIO 26` / `GPIO 25` | Onboard `A7670E` (`UART1`, `115200`) | Fixed on PCB (`PPP_MODEM_SIM7600`) |
| Modem `PWRKEY` / `RESET` / `DTR` / `RI` | `GPIO 4` / `27` / `14` / `13` | Onboard `A7670E` | `GPIO 13` (`RI`) wakes ESP32 from deep sleep (`EXT0` LOW) |
| W-Bus TX / RX / SLP *(W-Bus cars)* | `GPIO 21` / `19` / `18` | `LINTTL3` via MOSFET shifter (`TXI↔TXO`) | `UART2`, `2400 baud, 8E1` |
| **T91 Pin 4 Trigger Out** *(LIN/T91 cars)* | **`GPIO 22`** | `330 Ω` → `LTV-817-C` #1 → `IRF9Z34N` | Dedicated pin (never driven by UART; forced `LOW` at boot & sleep) |
| **T91 Pin 3 Status In** *(optional)* | **`GPIO 23`** | `LTV-817-C` #2 collector (`INPUT_PULLUP`) | Reads `LOW` while heating (`+12V` on T91 Pin 3) |
| Cabin Push-Button / Setup `BOOT` / LED | `GPIO 32` / `GPIO 0` / `GPIO 12` | Button → `GND` / onboard `BOOT` / LED | **Do not pull up `GPIO 12`** (strapping pin); avoid `GPIO 16`/`17` (PSRAM) |
| Power Rail | `5V` + `GND` | Single `5.0V` (3A) buck + inline `T2.5A` fuse | **Unplug `5V` buck jumper before connecting USB-C to a PC** |

---

## Analog Control via Telestart T91 / T100HTM (LIN-Bus Heaters)

### When to Use This Method
Use **`t91_analog_hold`** or **`t91_analog_pulse`** instead of W-Bus (`diag` / `telestart`) on vehicles whose factory Webasto communicates with the `R149` Telestart receiver over **LIN-bus** rather than `2400 baud` W-Bus (for example MQB VAG vehicles with `5Q0 963 513` / Telestart `T91` or `T100HTM`). No `LINTTL3` transceiver is needed — keep the factory Telestart receiver plugged in so the OEM keyfob continues to work.

### T91 / T100HTM 6-Pin Plug Wiring
| T91 Pin | Signal | Connection |
| --- | --- | --- |
| **Pin 1** | `+12V` constant (Terminal 30) | Inline `T2.5A` fuse → `5V` buck input + `IRF9Z34N` **Source (`S`)** |
| **Pin 2** | `LIN` bus (to Webasto ECU) | **Leave untouched** (stays connected to the factory T91 receiver) |
| **Pin 3** | Analog `+12V` status output *(optional)* | `2.2 kΩ` → `LTV-817-C` #2 Pin 1 (anode); Pin 2 → `GND`; Pin 4 → `GPIO 23` (`GPIO 0` on C3, `GPIO 12` on S2 Mini); Pin 3 → `GND` |
| **Pin 4** | External `+12V` start/stop trigger input | Often unpopulated (add matching crimp pin) ← `IRF9Z34N` **Drain (`D`)** |
| **Pin 6** | Ground (`GND` / Terminal 31) | Common ground for buck, ESP32, and optocouplers |

### Isolated High-Side `+12V` Switch (Pin 4 Assembly)
- **ESP32 side (`3.3V`):** `GPIO 22` *(or `GPIO 1` on ESP32-C3, `GPIO 11` on S2 Mini)* → **`330 Ω`** → `LTV-817-C` #1 **Pin 1** (anode); **Pin 2** (cathode) → `GND`.
- **Car side (`12V`):**
  - `IRF9Z34N` P-channel MOSFET (`-55V / -19A`, `±20V` max $V_{GS}$): **Source (`S`)** → fused `+12V` (Pin 1), **Drain (`D`)** → **T91 Pin 4**.
  - **`10 kΩ`** pull-up between **Gate (`G`)** and **Source (`S`)** *(guarantees MOSFET stays OFF during boot and deep sleep)*.
  - `LTV-817-C` #1 **Pin 4** (collector) → **`2.2 kΩ`** → `IRF9Z34N` **Gate (`G`)**; **Pin 3** (emitter) → `GND`. *(At `14.8V` charging, $V_{GS} \approx -12.1\text{ V}$, safely within rating; an optional `15V` Zener across `G–S` adds jump-start transient protection.)*
- **Pre-install check (5s jumper test):** Before building the harness, verify with a multimeter that Pin 3 goes `+12V` when running and Pin 4 is `0V` idle, then touch a fused `+12V` test jumper to **T91 Pin 4** for ~2 seconds and remove it (some factory LIN-only receiver revisions leave Pin 4 unconnected internally): if the heater stops when `+12V` is removed → select **`t91_analog_hold`**; if it stays running (and a second touch stops it) → select **`t91_analog_pulse`** in the `HehkuBus-Setup` portal.
- **Universal board & fail-safe isolation:** On all supported boards (`T-Call-A7670 V1.0`, `ESP32-C3`, `ESP32-S2 Mini`), the T91 analog pins are physically separate from W-Bus UART pins and forced `LOW` at boot and deep sleep (while `LINTTL3 SLP` is held `LOW` in T91 analog mode). You can populate both `LINTTL3` and the T91 opto/MOSFET circuit in one universal enclosure and pick the mode in software without risk of accidental `+12V` activation.
- **Already-running protection (fob / dash / car timer):** If the heater is already running when Home Assistant (or SMS `1`) sends `Start`, HehkuBus skips sending a duplicate start command/toggle pulse, adopts the running session in monitor mode (without W-Bus keep-alives), syncs Home Assistant to `heating`, and resets Home Assistant cleanly back to `idle` / `OFF` once the heater finishes (or stops it immediately if you toggle **Heat OFF** in Home Assistant). Passive idle check-ins remain quiet and never flip Home Assistant's Heat switch on automatically.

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

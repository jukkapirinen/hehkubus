# HehkuBus — VW Caddy Webasto Thermo Top V Remote Controller Plan

## 1. Project Overview

Remote control and telemetry for a factory-installed **Webasto Thermo Top V / VEVO (`7N0 963 272 A`, `Standheizer`, VCDS coding `0030012` or `0031012`)** in a **2011 VW Caddy (PQ35 platform)** using an **ESP32-C3**, a **LINTTL3 (SIT1021T)** W-Bus transceiver, and a **SIMCom SIM808** GSM/GPRS module.

- **Heater Control:** W-Bus (`2400 baud, 8E1`, XOR checksum) on **Pin 2** of the 8-pin heater connector (`1J0 973 714`). *(Cable already installed on Pin 2.)*
- **Cabin Blower:** Handled automatically by the factory Webasto ECU (`J364`) over `Komfort-CAN` to the HVAC unit. No external `K3` blower relay, `IPCU` PWM module, or Webasto software upgrade is required.
- **Connectivity:** Hybrid **Home Wi-Fi + SIM808 2G/GPRS** (2G active in mainland Finland through at least 2029) talking directly to an exposed **Home Assistant** instance over HTTPS/TLS, with **Call** and **SMS** wake/fallback.

---

## 2. Hardware & Power Architecture

### Core Components

| **Component** | **Role** | **Key Notes** |
| --- | --- | --- |
| **ESP32-C3 (External Wi-Fi Antenna)** | Main MCU & TLS stack | 2 hardware UARTs (`UART0` SIM808, `UART1` W-Bus) + native USB-C debug; ~10–50 µA deep sleep; 3.3V logic; external u.FL Wi-Fi antenna for cabin mounting. |
| **LINTTL3 (`SIT1021T`)** | W-Bus transceiver | Requires **12V** on `VIN` (won't run on 5V). Bridge `INH` to `LIN` on the right terminal block. **Bench-verified:** `RX`, `TX`, and `SLP` all pull up to **5V** internally, and `TX`/`RX` are **straight-through** (`ESP32 TX → LINTTL3 TX`, `ESP32 RX ← LINTTL3 RX`) via bi-directional MOSFET `TXI↔TXO` level shifters (avoid `RXI/RXO` resistor-divider channels). |
| **SIMCom SIM808 (`BK-808 v2`)** | 2G GSM/GPRS + GPS | Used as a PPPoS modem for ESP32 native TLS 1.2/1.3 (`Arduino-ESP32 v3 / pioarduino` `PPP.h`). **Spec: `PWRIN` = `5.0V–10.0V` MAX** (onboard `1084` linear LDO — do NOT connect raw 12V–14.8V car battery!). `5V` browns out under 2A bursts; feed via a **3A buck set to `6.8V–7.0V`** + `470–2200 µF` low-ESR cap. **SIM FDN note:** works with FDN ON **only** if `*99#` has valid TON/NPI `128` (invalid `255` is rejected by SIM808) — or turn FDN OFF. **Bench-verified:** €0.00 incoming call (`+CLIP` + `ATH`), two-way SMS (`1`/`0`/`s`/`?`/`ha`), **live 2G PPPoS HTTPS `200 OK`** to Home Assistant, and **`AT+CSCLK=0` TXD-wake idle** (`GPIO 3` LOW; `AT+CSCLK=1` only saves ~1 mA while muting `TXD` wake). |
| **Power Converters (2-Rail)** | Automotive power | **Buck #1 (`MP1584EN` ADJ) @ `6.8V–7.0V`** + `470 µF` cap → `BK-808 v2 PWRIN`. **Buck #2 (`5V`)** → `ESP32-C3 5V` + `Level Shifter HV` *(disconnect when USB-C plugged in)*. `LINTTL3 VIN` connects to fused car `+12V` (Terminal 30). |
| **Inline Fuse (`T2.5A` / `2A`)** | Circuit protection | Placed as close as possible to the `+12V` tap. |

### Logical Pin Mapping (Reference)

- **W-Bus (`UART1`, 2400 8E1):** `ESP32 GPIO 21 (TX)` → `LINTTL3 TX` | `ESP32 GPIO 20 (RX)` ← `LINTTL3 RX` | `ESP32 GPIO 10` → `LINTTL3 SLP` *(verified straight-through `TX→TX`/`RX←RX` on `SIT1021T`; all three LINTTL3 logic pins pull up to 5V — use bi-directional MOSFET level shifters on `TXI↔TXO` channels; for Phase 1 PoC, `SLP` can be left unconnected so `LINTTL3` stays awake)*.
- **Cabin Push-Button, Setup Button & Status LED:**
  - `ESP32 GPIO 4` (`INPUT_PULLUP`) — optional momentary cabin push-button to `GND`: toggles heating ON (`heat_min`, default 30 min) or stops any active HA/SMS/manual session and syncs Home Assistant.
  - `ESP32 GPIO 9` (onboard `BOOT` on ESP32-C3; `GPIO 0` on ESP32-S2 Mini) — tap `RST`, then hold for 3s to open the `HehkuBus-Setup` AP portal (also supported via `GPIO 4 → GND` at boot).
  - `ESP32 GPIO 8` (onboard blue LED, active-HIGH) = OFF when idle, solid ON while heating or while the Setup AP portal is active.
- **SIM808 (`UART0`, 9600 fixed via `AT+IPR=9600`):** `CN1` header pins: `PIN5 RXD ← ESP32 GPIO 6`, `PIN4 TXD → ESP32 GPIO 5` *(RTC wake-capable pin `0–5` — verified waking ESP32-C3 from deep sleep on incoming Call/SMS)*, `PIN0 SLEEP (DTR via R124) ← ESP32 GPIO 3` *(non-strapping RTC pin held LOW via `gpio_hold_en` for `AT+CSCLK=0` TXD-wake idle; avoid `GPIO 2` boot-strapping pin)*, `PIN3 PWRKEY` (shorted to GND via R104 by default).
- **Common Ground:** `ESP32-C3 GND`, `LINTTL3 GND`, `SIM808 GND`, and vehicle chassis ground tied together.

---

## 3. Cabin Mounting, Enclosure & Wiring Route

Mounting inside the cabin **above the radio** (in the upper dash storage container) protects the electronics from engine-bay condensation/road salt, puts constant `+12V` (`Terminal 30`) directly below at the Quadlock harness, and gives much better Wi-Fi/2G signal than low behind the glovebox.

### 3D-Printed Enclosure Design (Vibration-Proof for Perfboard Assembly)
- Parametric OpenSCAD enclosures, ready-to-print `.stl` editions, component measurements, and interactive T91 perfboard layouts are maintained in the companion [**hehkubus-hardware**](https://github.com/jukkapirinen/hehkubus-hardware/) repository ([Interactive 3D Explorer](https://jukkapirinen.github.io/hehkubus-hardware/)).

- **Filament:** **PETG** (or **ABS/ASA**) — do **not** use PLA (softens at ~55–60 °C inside a summer car dashboard).
- **2-Bay Tray + Screw-Down Lid (forgiving of overhangs & JST pigtails):**
  - **Main Bay:** Fits the `30 × 70 mm` perfboard + overhanging `BK-808 v2` and bucks, resting on **5 mm bottom standoff rails** so underside solder joints sit clear of the floor, anchored via `BK-808 v2` corner M3 holes and/or floor zip-tie slots.
  - **Side Bay (`LINTTL3`):** Dedicated pocket with zip-tie slots holding `LINTTL3` flat with its screw terminals accessible.
  - **Rattle-Free Foam Clamping:** Stick 3–5 mm closed-cell EVA foam strips inside the lid; fastening the lid with **4× M3 screws** (with captive hex-nut traps) gently clamps the uneven assembly with zero vibration rattle.
- **Strain Relief & Serviceability:**
  - Single side **cable exit with a zip-tie strain-relief bar** for `+12V`, `GND`, W-Bus, and the u.FL Wi-Fi/GSM coax leads (prevents any tug on JST or u.FL connectors).
  - Optional USB-C access cutout (until Phase 4 OTA is in place) + small viewing hole for the `GPIO 8` blue heating LED.
  - Tape the external Wi-Fi and GSM antennas away from the radio's metal cage; secure the box inside the above-radio container with **3M VHB tape** or **heavy-duty Velcro** for easy removal.

### W-Bus Wire Routing (Passenger Side — Webasto Side)

1. **Remove Glovebox (Lidded Touran 1T style):**
    - *Safety:* Keep **ignition OFF and key removed** while the passenger airbag deactivation switch is unplugged to avoid storing an airbag fault.
    - Remove under-dash foam cover, pry off right-side dash end-cap, unscrew all **T20 Torx** bolts (upper lip, bottom edge, side), slide out, and unplug light, airbag switch, and A/C cooling tube.
2. **Firewall Pass-Through (Two-Grommet Plenum Route):** *(Pin 2 cable already in place.)*
    - Route the W-Bus wire from behind the glovebox through **rubber plug #1** into the windshield rain tray (*Wasserkasten* / plenum chamber).
    - Pass through **rubber plug #2** from the rain tray into the right side of the engine bay.
    - Run down inside the original corrugated tube to **Pin 2** of the Webasto 8-pin connector.
    - Reseat both grommets flush, add a drip loop, and seal with **neutral-cure RTV silicone** to prevent rainwater leaks.

### Power & Ground

- **Constant `+12V` (Terminal 30):**
    - **Best:** Run a single fused wire across the lower dash to the driver-side interior fuse box (`SC`) using an **Add-a-Circuit (1A–2A fuse)** in an empty Terminal 30 slot.
    - **Closest:** Tap constant `+12V` (Terminal 30) behind the radio Quadlock harness with a **1A–2A inline fuse**.
    - *Avoid:* Do **not** use the glovebox light (`Terminal 30G`), which the BCM shuts off 15–30 minutes after locking the car.
- **Ground (`Terminal 31`):** M6 ring terminal to the factory chassis ground stud behind the passenger lower A-pillar kick panel or steel dash cross-beam.

---

## 4. Firmware & Control State Machine

The `ESP32-C3` spends most of its time in deep sleep (`~40 µA`), while the `SIM808` stays in low-power GSM idle paging (**`AT+CSCLK=0` with `GPIO 3` held `LOW`** — `BK-808 v2` has no `RI` pin on `CN1`, and bench testing confirmed `AT+CSCLK=1` only saves ~1 mA @ 14V while muting `TXD` wake; SIM808 firmware also does not support `AT+CSCLK=2`).

### 4-Mode Operation

1. **Scheduled Timer Wake (Every 1–2 Hours):**
    - Wakes from deep sleep, tries **home Wi-Fi first** (5s timeout), falls back to **SIM808 GPRS** (ESP32 handles TLS 1.2/1.3).
    - Polls Home Assistant (HTTPS webhook/endpoint) and reports battery voltage.
    - HA replies with JSON, e.g.:
        - `{"cmd": "none", "sleep_sec": 7200}` → sleep 2 hours.
        - `{"cmd": "none", "sleep_sec": 1800}` → schedule approaching, sleep until `remaining_time - 3 min`.
        - `{"cmd": "start", "duration": 30}` → start Webasto immediately.
    - *Clock Drift Protection:* Cap deep-sleep chunks at **1–2 hours** so the ESP32-C3's internal RC oscillator doesn't drift off schedule in sub-zero temperatures.
2. **Incoming Call (UART `TXD` RTC-GPIO Wake):**
    - Incoming `RING`/`+CLIP` on `BK-808 TXD` wakes the ESP32-C3 immediately.
    - ESP32 verifies whitelisted Caller ID (`+CLIP`), hangs up without answering (**€0.00**), and polls Home Assistant immediately (or triggers an instant start).
3. **Incoming SMS (UART `TXD` RTC-GPIO Wake — Offline Fallback):**
    - Works with **no Home Assistant or mobile data**.
    - Verifies whitelisted sender and executes `START 30`, `STOP`, or `STATUS` directly over W-Bus.
4. **Active Heating Loop:**
    - Drives `LINTTL3 SLP HIGH` and turns `GPIO 8` blue LED ON.
    - Sends W-Bus **Parking Heat (`0x21`)** + duration using configurable `wbus_mode` (`diag` `0xF4` default for stock `0030012`, or `telestart` `0x24` for VCDS `0031012` with full Climatronic dash LED & Stop button support), followed by **keep-alive (`0x44`)** every 10 seconds.
    - Polls W-Bus `0x50 0x07` (operating state, `0x00..0x62`) before keep-alives to detect dash-button stop / cooldown / lockout cleanly, reads `0x50 0x05` (with wake-break retry for idle telemetry) and `0x56 0x01` (Webasto fault codes), and polls Home Assistant every 60s for remote Stop commands.
    - Reports running state, battery voltage, coolant temp, operating state, fault code, RSSI, and firmware version back to Home Assistant, then returns to deep sleep when finished.

- **Home Assistant HACS Integration (`custom_components/hehkubus/`):**
    - **Multi-device UI Config Flow:** Add multiple cars/bench units via UI with unique `device_id` slugs, custom brand icons (`custom_components/hehkubus/brand/`), and auto-generated or custom `webhook_id` (redacted in Diagnostics).
    - **Zero-admin telemetry:** ESP32 POSTs JSON to `/api/webhook/<HA_WEBHOOK_ID>` (`local_only=False`).
    - **Non-admin command poll:** ESP32 GETs `/api/states/sensor.<device_id>_command` using a dedicated non-admin HA user token (`start` / `stop` / `ota` / `none`, `duration`, `sleep_sec`, `ota_channel`).
    - **Built-in state machine (zero HA automations required):** Syncs `switch.<id>_heat` on rising heating edge, resets both `switch.<id>_heat` and one-shot `switch.<id>_schedule_enabled` on heating stop, auto-resets one-shot `switch.<id>_ota_update` 15s after check-in, and exposes human-readable **Operating State** and **Fault** sensors.
- **SMS Commands (case-insensitive, stored on SIM via `AT+CNMI=2,1` + `AT+CMGL="REC UNREAD"` so zero SMSes are lost during deep sleep):**
    - Start: `1`, `1 20`, `on`, `on 20`, `h`, `l`, `start`, `start 20` (5–60 min, default 30)
    - Stop: `0`, `off`, `x`, `stop`
    - Status: `s`, `st`, `status`, `info` | Ping: `p`, `ping` | HA Sync: `ha`, `sync` | Help: `?`, `help`

### Cost & Battery Budget

- **Data Usage:** ~5–15 KB per HTTPS+TLS check (~€0.01/MB on Finnish prepaid) → ~€0.01–€0.02/day when away from home Wi-Fi; €0.00 at home.
- **Measured Idle Draw (Full Soldered System):** ESP32-C3 deep sleep (`~40 µA`) + `BK-808 v2` in `AT+CSCLK=0` TXD-wake idle + `LINTTL3` in sleep + both bucks = **bench-measured `0.015A / 0.210W @ 14V`** (~190 days on a 70 Ah battery, well below the car's own standby draw).

---

## 5. Implementation Roadmap

- **Phase 1: W-Bus & SIM808 PoC Verification — ✅ DONE**
    - **W-Bus Car Test:** Verified on bench and in the **2011 VW Caddy** on Webasto **Pin 2** (`ESP32-C3` + 2-channel MOSFET level shifter `TXI↔TXO` + `LINTTL3` + 3A buck + `GPIO 4` trigger). Confirmed heater starts **and** cabin blower fan turns on automatically over `Komfort-CAN` (dash button LED does not light on Pin 2 start; handled via `0x50 0x07` polling).
    - **SIM808 Bench Test:** Verified **€0.00 incoming call wake**, **two-way SMS**, and **live 2G PPPoS HTTPS/TLS (`HTTP 200 OK`)** on `Arduino-ESP32 v3 (pioarduino 53.03.13)` with clean return to AT mode.
- **Phase 2: Full Firmware (Wi-Fi + 2G PPPoS + Home Assistant + SMS + Deep Sleep) — ✅ DONE**
    - Implemented and bench-verified **Home Wi-Fi first** (`5s` timeout, €0.00) + **Elisa 2G PPPoS fallback** (35s TLS timeout + auto-retry) talking to Home Assistant (`POST /api/webhook/...` + `GET /api/states/sensor.hehkubus_command`, both **`200 OK`** with non-admin HA user).
    - Verified **€0.00 incoming call wake** → HA `start`/`stop`, **case-insensitive SMS shortcuts** (`1`/`0`/`s`/`?`/`p`/`ha`) with automatic HA status sync, 2-minute live HA telemetry updates during heating, and W-Bus `0x50 0x07` external-stop/fault detection.
    - Verified **`AUTO_DEEP_SLEEP = true`** (30s cold-boot USB grace window), **`GPIO 5` RTC deep-sleep wake** on live Call/SMS, and **`AT+CSCLK=0` (`GPIO 3` LOW)** full-system standby draw (**`0.015A / 0.210W @ 14V`** on the soldered perfboard).
- **Phase 3: GitHub CI, Cabin Wiring, Power & Final Assembly — ✅ DONE**
    - Published clean repository (`AGENTS.md`, `README.md`, `PLAN.md`, Gitleaks + custom PII secret-check CI, `include/secrets.h` gitignored) passing all 5 native unit & simulated controller test suites (`pio test -e native`), `pytest`, and `esp32-c3` + `esp32-s2-mini` builds.
    - Built PETG 2-bay 3D-printed enclosure (moved to [hehkubus-hardware](https://github.com/jukkapirinen/hehkubus-hardware/)), wired 2-rail power + `T2.5A` fuse + Pin 2 W-Bus in the 2011 VW Caddy, and verified live car operation.
- **Phase 4: Persistent Configuration (NVS), Setup Portal & GitHub OTA Updates — ✅ DONE**
    - **Persistent NVS Settings (`Preferences`):** Stores `device_id`, Wi-Fi, Home Assistant URL/token/webhook, comma-separated allowed phone(s), APN, `heat_min`, `wbus_mode` (`diag` `0xF4` / `telestart` `0x24`), `ota_channel` (`main` / `test`), and `ota_url` in NVS — auto-seeded from `secrets.h` on first boot so CI-built OTA updates never wipe credentials.
    - **Configuration Interfaces:** On-demand `HehkuBus-Setup` Wi-Fi AP web portal (`http://192.168.4.1`, opened via `RST` + hold `BOOT` `GPIO 9` 3s, `GPIO 4` 3s, or serial `portal`) with password Show toggles, `hehkubus-config.json` export/import, local `.bin` upload, and VCDS `0031012` / `02245` guidance.
    - **Dual-OTA Partition Table & GitHub Releases Pipeline:** 4 MB dual-OTA layout (`partitions_ota.csv`) with automatic boot rollback and Wi-Fi-only SHA-256 verified OTA via GitHub Actions rolling **`ota`** pre-release (`main` & `test` channels).
- **Phase 5: Native HACS Integration, Unified Versioning & VW `0031012` Dash Sync — ✅ DONE (`v0.5.2`)**
    - Replaced legacy YAML package with native HACS custom integration (`custom_components/hehkubus/`, local brand icons, 25 `pytest` tests, human-readable Webasto `0x00..0x62` Operating State and `0x56 0x01` Fault sensors).
    - Implemented unified SemVer versioning (`VERSION` == `manifest.json`, `scripts/version.py`, `vX.Y.Z` GitHub Releases for HACS alongside rolling `ota` pre-release).
    - Verified VW `7N0 963 272 A` coding **`0031012` + `wbus_mode = telestart` (`0x24`)** live on the Caddy: Climatronic dash LED lights up and the factory dash Stop button shuts down heating cleanly (harmless Priority-6 VCDS fault `02245` can be ignored).

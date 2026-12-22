# AGENTS.md — AI Agent Rules for HehkuBus

Follow these rules whenever modifying firmware, documentation, the HACS Home Assistant integration (`custom_components/hehkubus/`), or CI workflows in this repository.

## 1. Secrets & Personal Data (Strict)

- **Never commit `include/secrets.h`** (it must remain listed in `.gitignore`).
- **Never write real personal data** into any tracked file (code, comments, tests, `README.md`, `PLAN.md`, `custom_components/`, or `.github/`):
  - No real Home Assistant domains, DDNS hostnames, custom ports, or local IPs
  - No real phone numbers (use only placeholders like `+358500000000` or `+358501234567`)
  - No real Wi-Fi SSIDs, passwords, Bearer/JWT tokens, or Webhook IDs (use `hehkubus_REPLACE_WITH_SECRET_ID` in templates)
  - No personal names, usernames, file paths containing OS usernames, IMEIs, MAC addresses, or private Google Drive / Docs links
- Keep `include/secrets.h.example` valid C++ with empty/placeholder values so CI builds succeed without `include/secrets.h`.

## 2. Hardware & Automotive Safety Constraints

- **ESP32-C3 is 3.3V logic only:** `LINTTL3` (`SIT1021T`) pulls `TX`, `RX`, and `SLP` up to `5V` internally. Always route all three through bi-directional MOSFET level shifters (`TXI↔TXO` channels, not `RXI/RXO` dividers).
- **Avoid ESP32-C3 strapping pins:** Do not move `PIN_SIM_SLEEP` to `GPIO 2` (boot strapping pin). Keep `PIN_SIM_SLEEP` on `GPIO 3` and `PIN_SIM_RX` (deep-sleep wake) on RTC-capable `GPIO 5`. (`GPIO 9` onboard `BOOT` is only read *after* `RST` release for the Setup AP portal.)
- **SIM808 `BK-808 v2` power:** `PWRIN` is rated `5.0V–10.0V` MAX (onboard `1084` LDO). Never recommend connecting raw `12V–14.8V` car battery power directly to `BK-808 v2`.
- **SIM808 sleep & wake:** `BK-808 v2` has no `RI` pin on `CN1`. Normal deep sleep MUST keep `GPIO 3` `LOW` (`AT+CSCLK=0`) so `RING` / `+CMTI` on `TXD` (`GPIO 5`) wakes ESP32-C3. (`AT+CSCLK=1` mutes `TXD` wake and only saves ~1 mA @ 14V.)
- **USB-C backfeed protection:** Always remind the user to disconnect the `ESP32 5V` power jumper/JST before connecting USB-C to a PC.

## 3. Code Architecture, Versioning & Testing

- Keep C++ protocol parsers/encoders and state-machine logic pure C++ (no Arduino/ESP-IDF dependencies) inside `lib/` (`wbus_proto`, `modem_proto`, `ha_proto`, `ota_proto`, `heater_ctrl`) so they run under `[env:native]` unit tests.
- Keep HACS integration core logic pure Python (zero `homeassistant` imports, Python 3.9+ compatible) inside `custom_components/hehkubus/core.py` so it runs under plain `pytest`.
- Keep `VERSION`, `custom_components/hehkubus/manifest.json` (`"version"`), and the `include/config.h` fallback synchronized (`Z` = compatible fw-or-HACS patch; `Y` = breaking protocol change requiring both).
- Run `pytest tests/test_hehkubus.py -v`, `pio test -e native`, and `pio run -e esp32-c3` after code changes.
- PlatformIO Core `>= 6.1.16` is required for `pioarduino 53.03.13` (Arduino-ESP32 v3 `PPP.h` + `NetworkClientSecure`).
- Never weaken or bypass the CI secret-scanning job in `.github/workflows/ci.yml`, and keep the rolling `ota` GitHub Release marked `--prerelease` so HACS tracks only `vX.Y.Z` releases.

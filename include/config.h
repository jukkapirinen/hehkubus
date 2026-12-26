#pragma once

#include <stdint.h>

namespace config {

// Firmware version & OTA channel defaults (overridable via build flags in CI)
#ifndef HEHKUBUS_FW_VERSION
#define HEHKUBUS_FW_VERSION "0.5.3"
#endif
constexpr const char* FW_VERSION = HEHKUBUS_FW_VERSION;

#if defined(HEHKUBUS_BOARD_TCALL_A7670)
// LILYGO T-Call-A7670 V1.0 (ESP32-WROVER-E + SIMCom A7670E 4G LTE / 2G GSM)
// Note: GPIO 16/17 are reserved for WROVER PSRAM; GPIO 12 is onboard LED + strapping pin.
constexpr int SIM_UART_NUM = 1;
constexpr int WBUS_UART_NUM = 2;

// W-Bus UART2 (2400 baud, 8E1) -> LINTTL3 via MOSFET level shifters (W-Bus cars)
constexpr int PIN_WBUS_TX = 21;      // ESP32 TX -> Shifter TXI/TXO -> LINTTL3 TX
constexpr int PIN_WBUS_RX = 19;      // ESP32 RX <- Shifter TXI/TXO <- LINTTL3 RX
constexpr int PIN_WBUS_SLP = 18;     // ESP32 -> Shifter TXI/TXO -> LINTTL3 SLP (HIGH=active, LOW=sleep)

// Dedicated T91 / T100HTM analog trigger & status feedback (separate from UART TX for fail-safe OFF!)
constexpr int PIN_T91_OUT = 22;      // HIGH -> LTV-817-C #1 -> IRF9Z34N -> +12V to T91 Pin 4
constexpr int PIN_T91_STATUS = 23;   // INPUT_PULLUP <- LTV-817-C #2 <- T91 Pin 3 (LOW = heating)

// SIMCom A7670E (fixed on T-Call-A7670 V1.0 PCB)
constexpr int PIN_SIM_TX = 26;       // ESP32 TX -> A7670E RX
constexpr int PIN_SIM_RX = 25;       // ESP32 RX <- A7670E TX
constexpr int PIN_SIM_SLEEP = 14;    // MODEM_DTR_PIN (HIGH = sleep with AT+CSCLK=1, LOW = wake)
constexpr int PIN_SIM_WAKE = 13;     // MODEM_RING_PIN (RTC GPIO 13 EXT0 LOW wake on Call/SMS)
constexpr int PIN_SIM_PWRKEY = 4;    // BOARD_PWRKEY_PIN (boot pulse)
constexpr int PIN_SIM_RESET = 27;    // MODEM_RESET_PIN (active-LOW)
constexpr uint32_t SIM_BAUD = 115200;

constexpr int PIN_TRIGGER = 32;      // Optional momentary cabin button -> GND (INPUT_PULLUP)
constexpr int PIN_SETUP_BTN = 0;     // Onboard BOOT button (hold 3s after RST for Setup AP)
constexpr int PIN_STATUS_LED = 12;   // BOARD_LED_PIN (active-HIGH; do not pull up externally!)
#elif defined(ARDUINO_LOLIN_S2_MINI)
// Desk bench-test pinout for LOLIN ESP32-S2 Mini (no SIM808/LINTTL3 required)
constexpr int SIM_UART_NUM = 0;
constexpr int WBUS_UART_NUM = 1;

constexpr int PIN_WBUS_TX = 17;
constexpr int PIN_WBUS_RX = 18;
constexpr int PIN_WBUS_SLP = 16;

constexpr int PIN_T91_OUT = 11;
constexpr int PIN_T91_STATUS = 12;

constexpr int PIN_SIM_TX = 35;
constexpr int PIN_SIM_RX = 37;
constexpr int PIN_SIM_SLEEP = 33;
constexpr int PIN_SIM_WAKE = 37;
constexpr int PIN_SIM_PWRKEY = -1;
constexpr int PIN_SIM_RESET = -1;
constexpr uint32_t SIM_BAUD = 9600;

constexpr int PIN_TRIGGER = 0;       // S2 Mini onboard BOOT button (active-LOW)
constexpr int PIN_SETUP_BTN = 0;     // S2 Mini onboard BOOT button (Setup AP hold)
constexpr int PIN_STATUS_LED = 15;   // S2 Mini onboard blue LED (active-HIGH)
#else
// Final soldered car pinout for ESP32-C3 SuperMini
constexpr int SIM_UART_NUM = 0;
constexpr int WBUS_UART_NUM = 1;

// W-Bus UART1 (2400 baud, 8E1) -> LINTTL3 (SIT1021T) via MOSFET level shifters
constexpr int PIN_WBUS_TX = 21;      // ESP32 TX -> Shifter #1 TXI/TXO -> LINTTL3 TX
constexpr int PIN_WBUS_RX = 20;      // ESP32 RX <- Shifter #1 TXI/TXO <- LINTTL3 RX
constexpr int PIN_WBUS_SLP = 10;     // ESP32 -> Shifter #2 TXI/TXO -> LINTTL3 SLP (HIGH=active, LOW=sleep)

// Dedicated T91 analog pins on ESP32-C3 (separate from W-Bus UART1 for fail-safe OFF!)
constexpr int PIN_T91_OUT = 1;       // HIGH -> LTV-817-C #1 -> IRF9Z34N -> +12V to T91 Pin 4
constexpr int PIN_T91_STATUS = 0;    // INPUT_PULLUP <- LTV-817-C #2 <- T91 Pin 3 (LOW = heating)

// SIM808 (BK-808 v2) UART0 (direct 3.3V/2.8V logic, no level shifter needed)
constexpr int PIN_SIM_TX = 6;        // ESP32 TX -> BK-808 PIN5 (RXD / R)
constexpr int PIN_SIM_RX = 5;        // ESP32 RX <- BK-808 PIN4 (TXD / T) — RTC wake-capable (0..5)
constexpr int PIN_SIM_SLEEP = 3;     // ESP32 -> BK-808 PIN0 (SLEEP/DTR) — non-strapping, held LOW (AT+CSCLK=0)
constexpr int PIN_SIM_WAKE = 5;      // Wake on TXD (BK-808 v2 has no RI pin)
constexpr int PIN_SIM_PWRKEY = -1;
constexpr int PIN_SIM_RESET = -1;
constexpr uint32_t SIM_BAUD = 9600;  // Fixed via AT+IPR=9600

// Optional manual trigger (active-LOW: short to GND to heat) & status LED
constexpr int PIN_TRIGGER = 4;
constexpr int PIN_SETUP_BTN = 9;     // ESP32-C3 onboard BOOT button (hold after RST for Setup AP)
constexpr int PIN_STATUS_LED = 8;    // ESP32-C3 onboard blue LED (active-HIGH)
#endif

// Power-saving deep-sleep mode:
//   true  = car mode (polls HA on boot, waits 30s grace window for USB debugging, then sleeps automatically)
//   false = bench mode (stays awake indefinitely until 'sleep <sec>')
#if defined(HEHKUBUS_BENCH_BOARD)
constexpr bool AUTO_DEEP_SLEEP = false;
#else
constexpr bool AUTO_DEEP_SLEEP = true;
#endif
constexpr uint32_t BOOT_GRACE_MS = 30000;        // 30s cold-boot window for USB flashing/console
constexpr uint32_t GPIO_WAKE_LISTEN_MS = 18000;  // Stay awake 18s on Call/SMS wake to catch +CLIP / SMS

// W-Bus timing & protocol defaults
constexpr uint32_t WBUS_BAUD = 2400;
constexpr uint32_t WBUS_BREAK_LOW_MS = 25;
constexpr uint32_t WBUS_BREAK_HIGH_MS = 25;
constexpr uint32_t WBUS_SLP_WAKE_MS = 10;
constexpr uint32_t WBUS_RX_TIMEOUT_MS = 350;

// Active heating loop & connectivity defaults
constexpr uint8_t DEFAULT_HEAT_MINUTES = 30;
constexpr uint32_t KEEPALIVE_INTERVAL_MS = 10000;  // 10s keep-alive (0x44)
constexpr uint32_t TRIGGER_DEBOUNCE_MS = 100;
constexpr uint32_t WIFI_TIMEOUT_MS = 5000;         // Try Home Wi-Fi for 5s before 2G fallback
constexpr uint32_t DEFAULT_SLEEP_SEC = 3600;       // 1h default check-in interval
constexpr uint32_t MAX_SLEEP_SEC = 7200;           // 2h max chunk (cold-weather RTC drift protection)
constexpr uint32_t HA_ACTIVE_REPORT_MS = 60000;    // Poll HA (telemetry + stop cmd) every 60s while heating

}  // namespace config

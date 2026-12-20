#pragma once

#include <stdint.h>

namespace config {

// W-Bus UART1 pins (ESP32-C3 -> 5V/3.3V MOSFET level shifter -> LINTTL3 / SIT1021T)
// Verified on bench: SIT1021T uses straight-through TX->TX and RX<-RX naming.
constexpr int PIN_WBUS_TX = 21;   // ESP32 TX -> shifter -> LINTTL3 TX
constexpr int PIN_WBUS_RX = 20;   // ESP32 RX <- shifter <- LINTTL3 RX
constexpr int PIN_WBUS_SLP = 10;  // ESP32 -> shifter -> LINTTL3 SLP (leave unconnected in PoC)

// Phase 1 PoC Trigger Input (INPUT_PULLUP: short to GND = Heat ON, open = Heat OFF)
constexpr int PIN_TRIGGER = 4;

// Onboard ESP32-C3 blue status LED (active-HIGH on this board: LOW = OFF, HIGH = ON when heating)
constexpr int PIN_STATUS_LED = 8;

// SIM808 (BK-808 v2) UART0 pins (ESP32-C3 uses native USB-CDC, so UART0 is free)
constexpr int PIN_SIM_TX = 6;     // ESP32 TX -> BK-808 PIN5 (RXD)
constexpr int PIN_SIM_RX = 5;     // ESP32 RTC-wake RX <- BK-808 PIN4 (TXD) (GPIO 0-5 required for deep-sleep wake!)
constexpr int PIN_SIM_SLEEP = 3;  // ESP32 -> BK-808 PIN0 (SLEEP / DTR) (non-strapping RTC pin)
constexpr uint32_t SIM_BAUD = 9600;

// Power-saving deep-sleep mode:
//   true  = car mode (polls HA on boot, waits 30s grace window for USB debugging, then sleeps automatically;
//           wakes on timer or Call/SMS on GPIO 5, executes, and sleeps again)
//   false = bench mode (stays awake indefinitely until 'sleep <sec>')
constexpr bool AUTO_DEEP_SLEEP = true;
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
constexpr uint32_t HA_ACTIVE_REPORT_MS = 120000;   // Push live coolant/battery to HA every 2 min while heating

}  // namespace config

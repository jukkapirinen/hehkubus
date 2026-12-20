#include "power_mgr.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_sleep.h>

#include "config.h"

namespace power {

const char* wakeReasonName() {
    switch (esp_sleep_get_wakeup_cause()) {
        case ESP_SLEEP_WAKEUP_TIMER:
            return "timer";
        case ESP_SLEEP_WAKEUP_GPIO:
            return "gpio";
        default:
            return "boot";
    }
}

void enterDeepSleep(uint32_t sleepSec, int wakeGpio) {
    if (sleepSec < 60) {
        sleepSec = 60;
    }
    if (sleepSec > config::MAX_SLEEP_SEC) {
        sleepSec = config::MAX_SLEEP_SEC;
    }

    esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(sleepSec) * 1000000ULL);

    // ESP32-C3 supports deep-sleep GPIO wake on RTC GPIOs 0..5
    if (wakeGpio >= 0 && wakeGpio <= 5) {
        const gpio_num_t wg = static_cast<gpio_num_t>(wakeGpio);
        gpio_hold_dis(wg);
        pinMode(wakeGpio, INPUT_PULLUP);
        const uint64_t mask = (1ULL << wakeGpio);
        esp_deep_sleep_enable_gpio_wakeup(mask, ESP_GPIO_WAKEUP_GPIO_LOW);
        Serial.printf("[PWR] Entering deep sleep for %us (timer + GPIO %d LOW wake)...\n",
                      static_cast<unsigned>(sleepSec),
                      wakeGpio);
    } else {
        Serial.printf("[PWR] Entering deep sleep for %us (timer wake only; move SIM TXD to GPIO 0-5 for call/SMS wake)...\n",
                      static_cast<unsigned>(sleepSec));
    }

    // Lock held digital GPIOs (GPIO 3 HIGH for SIM808 SLEEP, GPIO 10 LOW for LINTTL3 SLP) across deep sleep
    gpio_deep_sleep_hold_en();

    Serial.flush();
    delay(50);
    esp_deep_sleep_start();
}

}  // namespace power

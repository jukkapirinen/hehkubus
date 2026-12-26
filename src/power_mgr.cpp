#include "power_mgr.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

#include "config.h"

namespace power {

const char* wakeReasonName() {
    switch (esp_sleep_get_wakeup_cause()) {
        case ESP_SLEEP_WAKEUP_TIMER:
            return "timer";
        case ESP_SLEEP_WAKEUP_GPIO:
#if defined(CONFIG_IDF_TARGET_ESP32) || defined(CONFIG_IDF_TARGET_ESP32S2) || defined(CONFIG_IDF_TARGET_ESP32S3)
        case ESP_SLEEP_WAKEUP_EXT0:
#endif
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

    // Enable deep-sleep GPIO wake (ESP32-C3 uses gpio_wakeup on 0..5; ESP32/S2/S3 use ext0 on RTC GPIOs)
#if defined(CONFIG_IDF_TARGET_ESP32C3)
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
        Serial.printf("[PWR] Entering deep sleep for %us (timer wake only)...\n",
                      static_cast<unsigned>(sleepSec));
    }
#elif defined(CONFIG_IDF_TARGET_ESP32) || defined(CONFIG_IDF_TARGET_ESP32S2) || defined(CONFIG_IDF_TARGET_ESP32S3)
    if (wakeGpio >= 0 && rtc_gpio_is_valid_gpio(static_cast<gpio_num_t>(wakeGpio))) {
        const gpio_num_t wg = static_cast<gpio_num_t>(wakeGpio);
        pinMode(wakeGpio, INPUT_PULLUP);
        // Wait briefly for an active-LOW RI pulse (call/SMS) to release before arming EXT0,
        // avoiding an immediate wake loop right after hanging up a call or receiving an SMS.
        const uint32_t waitStart = millis();
        while (digitalRead(wakeGpio) == LOW && (millis() - waitStart) < 3000UL) {
            delay(50);
        }
        rtc_gpio_pullup_en(wg);
        rtc_gpio_pulldown_dis(wg);
        esp_sleep_enable_ext0_wakeup(wg, 0);
        Serial.printf("[PWR] Entering deep sleep for %us (timer + EXT0 GPIO %d LOW wake)...\n",
                      static_cast<unsigned>(sleepSec),
                      wakeGpio);
    } else {
        Serial.printf("[PWR] Entering deep sleep for %us (timer wake only)...\n",
                      static_cast<unsigned>(sleepSec));
    }
#else
    (void)wakeGpio;
    Serial.printf("[PWR] Entering deep sleep for %us (timer wake only)...\n",
                  static_cast<unsigned>(sleepSec));
#endif

    // Lock held digital GPIOs (GPIO 3 HIGH for SIM808 SLEEP, GPIO 10 LOW for LINTTL3 SLP) across deep sleep
    gpio_deep_sleep_hold_en();

    Serial.flush();
    delay(50);
    esp_deep_sleep_start();
}

}  // namespace power

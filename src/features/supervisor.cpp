#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "app_config.h"
#include "core/app_state.h"
#include "drivers/led_driver.h"
#include "net/wifi_manager.h"
#include "core/timekeeper.h"
#include "features/sensor_task.h"
#include "storage/nvs_store.h"
#include "drivers/button_driver.h"
#include "net/http_client.h"
#include "core/identity.h"
#include "net/api_client.h"
#include "net/ota_manager.h"

static void uiTask(void*);
static void buttonTask(void*);
static void otaBootTask(void *);

static bool physPressed(int pin, bool activeLow) {
  int v = digitalRead(pin);
  return activeLow ? (v == LOW) : (v == HIGH);
}

// Returns true ONLY if BOTH buttons are already held at call time,
// and they remain held continuously for 'holdMs'. Otherwise returns false quickly.
static bool boot_combo_held(uint32_t holdMs, bool activeLow) {
  // Configure inputs (pullups for active-low buttons)
  pinMode(BTN1_PIN, activeLow ? INPUT_PULLUP : INPUT);
  pinMode(BTN2_PIN, activeLow ? INPUT_PULLUP : INPUT);

  // If both are NOT held right now → do not block
  if (!(physPressed(BTN1_PIN, activeLow) && physPressed(BTN2_PIN, activeLow))) {
    return false;
  }

  // Both are down now → require a continuous hold for the full duration
  const TickType_t tick = pdMS_TO_TICKS(10);
  const uint32_t start = millis();

  while ((millis() - start) < holdMs) {
    if (!(physPressed(BTN1_PIN, activeLow) && physPressed(BTN2_PIN, activeLow))) {
      return false; // released before timeout
    }
    vTaskDelay(tick); // yield so UI/LED continues to run
  }
  return true; // held long enough
}

// Maps bits to LED base pattern for the main status LED
static LEDPattern selectPatternMain() {
  auto bits = app_get_bits();
  if (bits & AppBits::OTA_ACTIVE)   return LEDPattern::FAST_BLINK;
  if (bits & AppBits::AP_MODE)      return LEDPattern::FAST_BLINK;
  if (bits & AppBits::CALIB_WAIT_REMOVE) return LEDPattern::DOUBLE_PULSE_2S; // calibrating
  if (bits & AppBits::CALIB_WAIT_100G) return LEDPattern::SOLID; // place 100g weight
  if (bits & AppBits::POSTING) return LEDPattern::SOLID; // posting = solid
  if (bits & AppBits::NET_UP) return LEDPattern::PULSE_5S; // online = subtle pulse
  return LEDPattern::SLOW_BLINK;                                  // default/connecting
}

// Auxiliary LED
static LEDPattern selectPatternAux() {
  auto bits = app_get_bits();
  if (bits & AppBits::OTA_ACTIVE)  return LEDPattern::FAST_BLINK;
  if (bits & AppBits::AP_MODE) return LEDPattern::SOLID; // in setup portal
  if (bits & AppBits::CALIB_WAIT_REMOVE) return LEDPattern::OFF; // calibrating
  if (bits & AppBits::CALIB_WAIT_100G) return LEDPattern::DOUBLE_PULSE_2S;
  if (bits & AppBits::POSTING) return LEDPattern::SOLID; // posting = solid
  if (bits & AppBits::READY)  return LEDPattern::PULSE_1S;
  return LEDPattern::OFF;
}

void supervisor_start() {
  // Initial mode & LED
  app_set_mode(AppMode::WIFI_CONNECTING); // default at boot for now

  led_init_gpio(LedId::LED1, LED1_PIN, /*activeLow=*/true);
  led_init_gpio(LedId::LED2, LED2_PIN, /*activeLow=*/true);

  // Optional: mirror LED1 to built-in WS pixel on pin 8, ON = green
  led_enable_ws2812_mirror(/*dataPin=*/8, /*r*/0,/*g*/255,/*b*/0);

  // Default patterns at boot
  led_setPattern(LedId::LED1, LEDPattern::SLOW_BLINK);
  led_setPattern(LedId::LED2, LEDPattern::OFF);

  nvs_init("smartscale");

  // Indicate we’re checking for boot combo
  led_setPattern(LedId::LED1, LEDPattern::FAST_BLINK);
  Serial.println("[BOOT] Hold BOTH buttons ~3s to clear Wi-Fi creds...");

  if (boot_combo_held(BOOT_WIPE_HOLD_MS, /*activeLow=*/true)) {
    Serial.println("[BOOT] Combo detected → clearing Wi-Fi creds");
    led_setPattern(LedId::LED1, LEDPattern::SOLID);

    vTaskDelay(pdMS_TO_TICKS(1000));

    nvs_remove_key(WIFI_KEY_SSID);
    nvs_remove_key(WIFI_KEY_PASS);

    vTaskDelay(pdMS_TO_TICKS(300));
    ESP.restart();
  }

  // continue normal boot
  led_setPattern(LedId::LED1, LEDPattern::SLOW_BLINK);

  http_init(SERVER_BASE_URL);
  wifi_start();
  timekeeper_start();

  ButtonDriverConfig bcfg{
    .pin1 = BTN1_PIN,
    .pin2 = BTN2_PIN,
    .activeLow = true,
    .debounceMs = BTN_DEBOUNCE_MS,
    .shortMinMs = BTN_SHORT_MIN_MS,
    .longPressMs = BTN_LONG_MS
  };
  buttons_start(bcfg);

  sensor_start();

  // Start UI task
  xTaskCreatePinnedToCore(
    uiTask,
    "ui",
    TASK_STACK_UI,
    nullptr,
    TASK_PRIO_UI,
    nullptr,
    (TASK_CORE_UI < 0) ? tskNO_AFFINITY : TASK_CORE_UI
  );

  xTaskCreatePinnedToCore(
    buttonTask,
    "btn_handler",
    TASK_STACK_BTN_HANDLER,
    nullptr,
    TASK_PRIO_BTN_HANDLER,
    nullptr,
    (TASK_CORE_BTN_HANDLER < 0) ? tskNO_AFFINITY : TASK_CORE_BTN_HANDLER
  );

  xTaskCreatePinnedToCore(
    otaBootTask, "otaBoot",
    TASK_STACK_OTA_HANDLER,                // stack (OTA uses HTTP/Update; keep >=8k)
    nullptr,
    TASK_PRIO_OTA_HANDLER,  // low priority is fine
    nullptr,
    (TASK_CORE_OTA_HANDLER < 0) ? tskNO_AFFINITY : TASK_CORE_OTA_HANDLER                // core (pick 0/1 or -1 for no affinity)
  );
}

static void uiTask(void*) {
  LEDPattern curMain = LEDPattern::SLOW_BLINK;
  LEDPattern curAux  = LEDPattern::OFF;

  for (;;) {
    LEDPattern desMain = selectPatternMain();
    LEDPattern desAux  = selectPatternAux();

    if (desMain != curMain) {
      curMain = desMain;
      led_setPattern(LedId::LED1, curMain);
      Serial.printf("[LED1] pattern → %s\r\n", led_patternName(curMain));
    }
    if (desAux != curAux) {
      curAux = desAux;
      led_setPattern(LedId::LED2, curAux);
      Serial.printf("[LED2] pattern → %s\r\n", led_patternName(curAux));
    }

    // Tick both LEDs once per loop
    led_tick_all();
    vTaskDelay(pdMS_TO_TICKS(LED_TICK_MS));
  }
}

static void buttonTask(void*) {
  for (;;) {
    ButtonEvent ev;
    if (buttons_get_event(ev, portMAX_DELAY)) {   // block until event
      // Only the sensor task may touch the HX711. Keep the command set
      // until it finishes so repeated button presses cannot overlap.
      const auto bits = app_get_bits();
      if (!(bits & AppBits::SENSOR_INITIALIZED) || (bits & AppBits::SENSOR_COMMANDS)) {
        Serial.println("[BTN] Sensor busy or unavailable");
        continue;
      }
      if (ev.type == ButtonEventType::BOTH_LONG) {
        if (bits & AppBits::READY) {
          Serial.println("[BTN] Finish the session before calibration");
          continue;
        }
        app_set_bits(AppBits::CALIB_ACTIVE);
      }
      else if (ev.type == ButtonEventType::BTN1_SHORT) {
        app_set_bits(AppBits::TARE_REQUEST);
      }
      else if (ev.type == ButtonEventType::BTN2_SHORT) {
        const bool wasReady = (app_get_bits() & AppBits::READY);
        const uint32_t ts = time_epoch();

        if(!wasReady){
          app_set_bits(AppBits::READY);
          Serial.println("[BTN] READY set (measurement started)");
          if (SERVER_BASE_URL[0]) {
            bool ok = api_post_ready(ts);
            Serial.printf("[BTN] READY → POST %s\r\n", ok ? "OK" : "FAIL");
          }
        }
        else{
          app_clear_bits(AppBits::READY);
          Serial.println("[BTN] FINISH (measurement stopped)");
          if (SERVER_BASE_URL[0]) {
            bool ok = api_post_finish(ts);
            Serial.printf("[BTN] FINISH → POST %s\r\n", ok ? "OK" : "FAIL");
          }
        }
      }
    }
  }
}

static void otaBootTask(void *){
  if (!MANIFEST_URL[0] || !ROOT_CA[0]) {
    vTaskDelete(nullptr);
    return;
  }
  // Give system time to boot, Wi-Fi to start trying, etc.
  vTaskDelay(pdMS_TO_TICKS(OTA_BOOT_DELAY_MS));

  const TickType_t start = xTaskGetTickCount();

  for (;;) {
    const uint32_t bits = app_get_bits();
    const bool ready = bits & AppBits::READY;
    const bool netUp = bits & AppBits::NET_UP;

    // If the user armed the scale → skip OTA this boot
    if (ready) {
      Serial.println("[OTA] Boot check skipped: READY=1");
      vTaskDelete(nullptr);
    }

    // If network is up and still not READY → do a single OTA check
    if (netUp && !ready) {
      Serial.println("[OTA] Boot check: NET_UP && READY=0 → checking…");
      OTA::checkAndUpdate(false);   // this may reboot; otherwise returns
      vTaskDelete(nullptr);               // done forever on this boot
    }

    // Timeout: if NET_UP didn’t arrive in time, give up for this boot
    if ((xTaskGetTickCount() - start) >= pdMS_TO_TICKS(OTA_NET_WINDOW_MS)) {
      Serial.println("[OTA] Boot check skipped: NET not up within window");
      vTaskDelete(nullptr);
    }

    vTaskDelay(pdMS_TO_TICKS(OTA_POLL_MS));
  }
}

#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "app_config.h"
#include "drivers/hx711_driver.h"
#include "core/app_state.h"
#include "features/calibration.h"
#include "features/weight_detector.h"
#include "net/api_client.h"

// --- Pins (set to your wiring) ---
static constexpr int HX_DOUT = 1;
static constexpr int HX_SCK  = 10;

// --- Calibration factor ---
// If unknown, set to 1.0 so "units" are raw counts.
// After calibration set proper factor so HX::getUnits() returns grams.
static constexpr float INITIAL_SCALE = 42.40f;

// --- RTOS task entry ---
static void sensorTask(void*);

void sensor_start() {
  xTaskCreatePinnedToCore(
    sensorTask,
    "sensor",
    TASK_STACK_SENSOR,
    nullptr,
    TASK_PRIO_SENSOR,             // priority
    nullptr,
    (TASK_CORE_SENSOR < 0) ? tskNO_AFFINITY : TASK_CORE_SENSOR
  );
}

static void sensorTask(void*) {
  Serial.printf("[SENSOR] init HX711...\r\n");
  if (!HX::init(HX_DOUT, HX_SCK, 128)) {
    Serial.printf("[SENSOR] HX711 not ready (check pins/wiring)\r\n");
    vTaskDelete(nullptr);
    return;
  }

  HX::setCalibrationFactor(INITIAL_SCALE);

  calibration_try_load();

  // Tare at boot (scale empty!)
  vTaskDelay(pdMS_TO_TICKS(2000));
  (void)HX::getUnits(20);   // throw away
  HX::tare(50);
  Serial.printf("[SENSOR] tared\r\n");

  WeightDetector detector(DELTA_SEND_G, STABILITY_BAND_G, STABILITY_MS);
  app_set_bits(AppBits::SENSOR_INITIALIZED);

  for (;;) {
    // Wake on a button command or after the usual pause between readings.
    const auto commands = xEventGroupWaitBits(app_events(), AppBits::SENSOR_COMMANDS,
                                              pdFALSE, pdFALSE, pdMS_TO_TICKS(100));
    if (commands & AppBits::SENSOR_COMMANDS) {
      if (commands & AppBits::TARE_REQUEST) {
        HX::tare(30);
        Serial.println("[BTN] Tare done");
      } else {
        const bool ok = calibration_run_100g();
        Serial.printf("[BTN] Calibration %s\r\n", ok ? "OK" : "FAILED");
      }
      // Calibration also tares before checking the reference, even if it fails.
      detector.reset();
      app_clear_bits(AppBits::SENSOR_COMMANDS | AppBits::CALIB_WAIT_100G);
      continue;
    }

    const float reading = HX::getUnits(10);
    if (app_get_bits() & AppBits::SENSOR_COMMANDS) continue;
    if (!detector.observe(reading, millis())) continue;

    const float finalVal = HX::getUnits(20);
    const auto bits = app_get_bits();
    if (bits & AppBits::SENSOR_COMMANDS) continue;

    const float prev = detector.baseline();
    float diff;
    if (!detector.confirm(finalVal, diff)) continue;

    Serial.printf("[MEAS] %s stable: Δ%.1f g (now %.1f g, prev %.1f g)\r\n",
                  diff > 0 ? "ADD" : "REMOVE", diff, finalVal, prev);
    if (!(bits & AppBits::READY)) {
      Serial.println("[MEAS] not ready; not posting and not queueing");
    } else if (!SERVER_BASE_URL[0]) {
      Serial.println("[MEAS] Local measurement only");
    } else if (bits & AppBits::NET_UP) {
      const bool ok = api_post_weight(diff, DEVICE_NAME);
      Serial.printf("[MEAS] post Δweight %.2f → %s\r\n", diff, ok ? "OK" : "FAIL");
    } else {
      Serial.println("[MEAS] offline, skipped post");
    }
  }
}

# Firmware architecture

[Overview](../README.md) · [Setup](setup.md) · [Network integration](network.md)

## Task coordination

The Arduino [entry point](../src/main.cpp) initializes shared state and starts the [supervisor](../src/features/supervisor.cpp). FreeRTOS tasks then run independently on the ESP32-C3. A queue delivers button events, and an event group shares flags such as network availability, calibration state and session readiness.

| Module | Responsibility |
| --- | --- |
| [Sensor task](../src/features/sensor_task.cpp) | Initializes the HX711, tares at startup and identifies stable changes |
| [Button driver](../src/drivers/button_driver.cpp) | Debounces two inputs, recognizes a joint hold and queues events |
| [Supervisor](../src/features/supervisor.cpp) | Handles button events, chooses LED patterns and schedules the boot update check |
| [Calibration](../src/features/calibration.cpp) | Takes empty and loaded references, checks polarity and saves the factor |
| [Wi-Fi manager](../src/net/wifi_manager.cpp) | Loads provisioned credentials, reconnects and starts the setup portal when needed |
| [Timekeeper](../src/core/timekeeper.cpp) | Synchronizes over NTP and supplies Unix time for session events |
| [NVS storage](../src/storage/nvs_store.cpp) | Persists Wi-Fi settings, calibration and device identity |

## Stable weight detection

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Stabilizing: Absolute change reaches 20 g
    Stabilizing --> Stabilizing: Outside the band, reset candidate
    Stabilizing --> Idle: Change falls below 20 g
    Stabilizing --> Confirming: Within 6 g for 800 ms
    Confirming --> Idle: Final average fails either check
    Confirming --> Accepted: Final average passes both checks
    Accepted --> Idle: Log signed change and update baseline
```

The [detector](../src/features/weight_detector.h) compares each ten-sample reading with the last accepted weight. The first reading in the candidate band starts the timer. Moving outside the band restarts the check. Returning to within 20 g of the baseline cancels it. The final 20-sample average must still be at least 20 g from the baseline and within 6 g of the candidate. A rejected change leaves the baseline intact.

The stability window is a minimum duration. HX711 reads block while acquiring samples, so the complete measurement can take longer. Adjust `DELTA_SEND_G`, `STABILITY_BAND_G` and `STABILITY_MS` in [app_config.h](../src/app_config.h) for the mechanical setup.

## Session and network behavior

The sensor task owns the HX711. After boot tare it sets `SENSOR_INITIALIZED`. The button handler requests tare or calibration through the event group. The task discards any pending measurement, completes the command between reads and resets the detector to zero. Calibration also tares the platform, even if the reference step fails.

The `READY` flag controls reporting. Starting a session preserves the current baseline. Stable readings continue updating the baseline outside a session. Finish the session before calibrating so the reference mass stays out of the reports.

With a configured endpoint, an active session and a Wi-Fi connection, the sensor task calls the HTTPS client directly. A slow request can delay the next acquisition. The [LittleFS queue](../src/storage/spool_queue.cpp) has enqueue and flush routines, but the supervisor does not start the queue and the sensor task does not call it. Failed or offline measurements are not replayed.

## Running the detector tests

From the repository root, use a C++11 compiler to run the [host tests](../tests/weight_detector_test.cpp). They supply synthetic weights and timestamps directly to the detector. No ESP32 or local configuration is required.

```sh
g++ -std=c++11 -Wall -Wextra -Isrc tests/weight_detector_test.cpp -o weight-test
./weight-test
```

In PowerShell, run `.\weight-test.exe` after compilation. A successful run prints `Weight detector tests passed`. Use the [bench check](setup.md#bench-check) for the sensor, buttons and LEDs.

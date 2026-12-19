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
    Stabilizing --> Accepted: Within 6 g for 800 ms
    Accepted --> Idle: Average 20 samples and update baseline
```

The sensor task compares its ten-sample reading with the last accepted weight. It resets the timer whenever the reading leaves the candidate band. A final average provides the new baseline. The difference is positive for additions and negative for removals.

The stability window is a minimum duration. HX711 reads block while acquiring samples, so the complete measurement can take longer. Adjust `DELTA_SEND_G`, `STABILITY_BAND_G` and `STABILITY_MS` in [app_config.h](../src/app_config.h) for the mechanical setup.

## Session and network behavior

The sensor task pauses while calibration or tare is active. The ready flag controls reporting. Starting a session does not tare the scale. Stable readings continue updating the baseline outside a session.

With a configured endpoint, an active session and a Wi-Fi connection, the sensor task calls the HTTPS client directly. A slow request can delay the next acquisition. The [LittleFS queue](../src/storage/spool_queue.cpp) has enqueue and flush routines, but the supervisor does not start the queue and the sensor task does not call it. Failed or offline measurements are not replayed.

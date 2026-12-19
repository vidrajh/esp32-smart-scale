# ESP32 Smart Scale

Firmware for a Wi-Fi scale that measures how much weight was added or removed. An ESP32-C3 reads a load cell through an HX711, waits for the reading to settle, and records the difference from the previous stable weight.

For example, if the scale settles at 350 g and then at 275 g, the next event is **−75 g**. This lets a receiving application distinguish an addition from a removal without processing a continuous stream of sensor readings.

[Measurement logic](src/features/sensor_task.cpp) · [Hardware and calibration](docs/setup.md) · [Firmware architecture](docs/architecture.md) · [Network integration](docs/network.md)

## From a reading to an event

```mermaid
flowchart LR
    A["Load cell"] --> B["HX711"]
    B --> C["ESP32-C3"]
    C --> D{"Stable change?"}
    D -- Yes --> E["Signed change in grams"]
    E --> F["Serial monitor"]
    E --> G["Optional HTTPS report"]
    D -- No --> C
```

The [sensor task](src/features/sensor_task.cpp) averages ten samples per reading. A change of **20 g or more** starts a stability check. Readings must stay within **±6 g** of a candidate value for **800 ms** before the task takes a final 20-sample average. The firmware updates its baseline even when reporting is off.

These are configurable detection thresholds. They describe the algorithm, not the accuracy of the load cell.

## Hardware and controls

The firmware uses the Arduino framework and FreeRTOS on an ESP32-C3. Two push buttons control weighing and calibration. Two status LEDs provide feedback without a display.

| Action | Result |
| --- | --- |
| Tap button 1 | Tare the scale |
| Tap button 2 | Start or finish a measurement session |
| Hold both for 2 seconds during operation | Calibrate with a 100 g reference mass |
| Hold both through startup for 3 seconds | Clear the saved Wi-Fi credentials and restart |

The built-in Wi-Fi setup page saves the network settings in nonvolatile storage. The calibration factor and the optional server-assigned device ID also survive a restart.

## Build

Install Python 3 and PlatformIO Core, then run these commands from the repository root.

```sh
python tools/configure.py
pio run
```

The first command creates an ignored `include/local_config.h` with a unique setup password. It preserves any existing configuration. The [example header](include/local_config.example.h) lists the available settings.

For a first bench test, leave the server and update URLs empty. Follow the [wiring and calibration guide](docs/setup.md), then open the serial monitor at **115200 baud**. The scale can report readings locally without a backend.

## Project scope

- **Measurement** — Boot tare, two-point calibration, stable change detection and signed weight events.
- **Connectivity** — Wi-Fi provisioning, NTP time synchronization, optional device registration and HTTPS session reports.
- **Updates** — An optional boot-time check for a firmware manifest, skipped when a session is already active at the check.
- **Offline behavior** — The scale continues measuring locally. The active measurement task skips offline reports. The separate LittleFS queue implementation is currently unused.

The repository contains the firmware and setup portal. The receiving API and firmware hosting service are separate systems.

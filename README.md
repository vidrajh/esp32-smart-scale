# ESP32 Smart Scale

A battery-powered scale for tracking food waste in kitchens. Leave a container on the platform and the ESP32-C3 records how much goes in or comes out. If the weight settles at **350 g** and then **275 g**, the scale reports **−75 g**.

<p align="center">
  <img src="docs/images/prototype.png" width="460" alt="Stainless steel scale with adjustable feet, front-panel buttons, status lights and a battery gauge">
  <br>
  <em>The 60 kg prototype built for the Food IQ team project.</em>
</p>

[Wiring and calibration](docs/setup.md) · [Firmware architecture](docs/architecture.md) · [Network integration](docs/network.md)

## How a measurement works

The ESP32-C3 reads a load cell through an HX711 amplifier. The [sensor task](src/features/sensor_task.cpp) averages ten samples at a time and compares the result with the last accepted weight.

1. A change of **20 g or more** starts a stability check.
2. Readings must stay within **±6 g** of the candidate weight for **800 ms**. Movement outside that band restarts the check.
3. A final **20-sample average** confirms the change. If it still meets the threshold and stays in the band, the scale logs the signed difference and adopts the new weight as its baseline.

These [settings](src/app_config.h) control event detection. The 6 g band is a stability check. Actual accuracy depends on the load cell, mounting and calibration.

## First bench test

Use the [GPIO table](docs/setup.md#pin-assignments) to wire the board. With Python 3 and PlatformIO Core installed, run the following from the repository root.

```sh
python tools/configure.py
pio run
pio run -t upload
pio device monitor -b 115200
```

The [configuration script](tools/configure.py) creates a private `include/local_config.h` with a unique setup password. It preserves an existing file. Leave the API and update URLs empty for a local test.

Start with an empty platform and wait for `[SENSOR] tared`. Connect to **Scale-Setup** using the generated password, enter the router credentials and let the board restart. Follow the [100 g calibration steps](docs/setup.md#calibrate-with-100-g), then add and remove the reference mass. Expect an `ADD` near +100 g and a `REMOVE` near −100 g in the serial monitor.

| Control | Action |
| --- | --- |
| Tap button 1 | Tare the current load and reset the measurement baseline |
| Tap button 2 | Start or finish a reporting session |
| Hold both for 2 seconds outside a session | Calibrate with a 100 g reference mass |
| Hold both through startup for 3 seconds | Clear saved Wi-Fi credentials and restart |

## What gets sent

The scale logs accepted changes locally even outside a session. Starting a session keeps the current baseline. During a session, a connected board with a configured API sends the signed change in grams over HTTPS. Offline readings and failed reports are **not replayed**.

The [network guide](docs/network.md) covers device registration, session events, certificates and optional boot-time firmware updates. The receiving API and firmware hosting service are separate from this repository.

## Tests

The [detector tests](tests/weight_detector_test.cpp) run on a computer with a C++11 compiler. They cover signed changes, tare, rejected disturbances, threshold boundaries and timer rollover. See the [test commands](docs/architecture.md#running-the-detector-tests) and [physical bench checklist](docs/setup.md#bench-check).

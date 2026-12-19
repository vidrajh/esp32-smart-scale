# Wiring and calibration

[Overview](../README.md) · [Architecture](architecture.md) · [Networking](network.md)

## Pin assignments

The [PlatformIO environment](../platformio.ini) uses the Adafruit QT Py ESP32-C3 board profile. The table lists GPIO numbers as used in the firmware.

| Peripheral | GPIO | Configuration |
| --- | ---: | --- |
| HX711 DOUT | 1 | Data from the amplifier |
| HX711 SCK | 10 | Clock to the amplifier |
| Button 1 | 3 | Active low, internal pull-up |
| Button 2 | 7 | Active low, internal pull-up |
| Main status LED | 5 | Active low |
| Auxiliary LED | 4 | Active low |
| WS2812 pixel | 8 | Mirrors the main indicator in green |

The HX711 pins are defined in [sensor_task.cpp](../src/features/sensor_task.cpp). The button and indicator pins are in [app_config.h](../src/app_config.h). The WS2812 data pin is fixed in the [LED driver](../src/drivers/led_driver.cpp).

## First start

1. Run `python tools/configure.py` from the repository root. Read the generated setup password in `include/local_config.h`.
2. Connect the intended ESP32-C3 board. Run `pio run -t upload` to build and flash, then `pio device monitor -b 115200` to view diagnostics.
3. Leave the platform empty until the serial monitor reports `[SENSOR] tared`. On startup the firmware loads the saved scale factor if available, then establishes a fresh zero.
4. With no saved Wi-Fi credentials, connect to the **Scale-Setup** access point. Open the address printed by the serial monitor if the setup page does not appear automatically. Enter the router SSID and password, save and wait for the restart.

The setup portal also opens after ten failed connection attempts. It restarts the board after ten minutes of inactivity. Holding both buttons at boot clears the saved network credentials and leaves the calibration factor and device ID in place. Release the buttons once the reset begins.

## Calibrate with 100 g

Complete Wi-Fi setup first so the portal indicators do not mask the calibration signals. Perform calibration outside a reporting session.

1. With the platform empty and the board running, hold both buttons for two seconds and release them.
2. Keep the platform empty while the main LED gives a double pulse. The firmware tares the sensor and captures an unloaded reference.
3. When the main LED stays on and the auxiliary LED gives a double pulse, place **100 g** on the platform within ten seconds. Keep it still until verification finishes.
4. Check for a reading near 100 g and `[CAL] Done. Factor saved.` in the serial monitor. If the reference times out or the change is too small, check the load and wiring before retrying. If storage fails, the new factor only lasts until restart.
5. Remove the reference mass. Allow the scale to settle before starting a session.

The [calibration routine](../src/features/calibration.cpp) calculates counts per gram as the difference between the loaded and unloaded raw averages divided by 100. It stores the factor in NVS under `cal_scale`.

## Bench check

| Step | Expected observation |
| --- | --- |
| Start with the platform empty | Serial output confirms the boot tare |
| Tap button 2 | The session becomes ready and the auxiliary LED pulses once per second when connected |
| Add a 100 g reference and wait | The serial log identifies an addition close to +100 g |
| Remove the reference and wait | The log identifies a removal close to −100 g |
| Place an empty container on the scale, wait for the addition, then tap button 1 | After `[BTN] Tare done`, leaving the container in place produces no removal event |
| Add 100 g to the tared container | The log shows an addition close to +100 g |
| Tap button 2 again | The session finishes |
| Restart with the platform empty | The saved scale factor loads before the boot tare |

These are expected observations for testing on a physical scale. Actual results depend on the sensor, mounting and calibration.

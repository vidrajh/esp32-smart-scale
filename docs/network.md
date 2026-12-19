# Network integration

[Overview](../README.md) · [Setup](setup.md) · [Architecture](architecture.md)

## Local settings

Run `python tools/configure.py` to create `include/local_config.h`. The [template](../include/local_config.example.h) is tracked. The generated header, compiled binaries and build directory are ignored by Git. Keep firmware binaries private because the setup password is compiled into them.

| Setting | Purpose |
| --- | --- |
| `AP_SSID`, `AP_PASS` | Network name and password for the scale's setup access point |
| `DEVICE_NAME` | Short, form-safe name included in weight reports |
| `SERVER_BASE_URL` | Optional HTTPS endpoint shared by registration, session and weight reports |
| `MANIFEST_URL` | Optional HTTPS URL for the update manifest |
| `ROOT_CA` | PEM-encoded root CA certificate data for the configured HTTPS services |

Leave both URLs empty for local measurement. Wi-Fi setup and NTP still run. The router credentials are entered through the device's setup portal and stored on the board. The setup page uses local HTTP, so provision on a trusted network.

To enable an integration, set its URL and the corresponding CA certificate data, then rebuild and flash. The API and OTA clients require HTTPS and a configured trust anchor. The clock must be correct for certificate verification. Check the time synchronization messages if an early request fails.

## Reporting API

The [API client](../src/net/api_client.cpp) sends form-encoded POST requests. All four paths are empty by default, so the configured base URL receives the requests with a trailing slash. The [HTTP client](../src/net/http_client.cpp) accepts a 2xx response and can retry twice. A receiver should tolerate duplicate events.

| Request | Fields | Meaning |
| --- | --- | --- |
| Registration | `mac`, `id` | Sent after connection. An unknown ID is sent as `none`. |
| Start | `mac`, `id`, `event=ready`, `ts` | Starts a reporting session |
| Weight | `mac`, `id`, `name`, `w` | Signed difference in grams, formatted to two decimal places |
| Finish | `mac`, `id`, `event=finish`, `ts` | Ends a reporting session |

Registration can return JSON containing a string field named `device_id`. The board stores a changed ID in NVS. Session timestamps are Unix seconds, or zero when network time is unavailable. Use simple identifiers without spaces or form delimiters because the client constructs the body directly.

## Firmware updates

The [OTA manager](../src/net/ota_manager.cpp) checks a JSON manifest once during startup when configured. After a 15-second delay the supervisor waits up to 60 seconds for the network. A ready session at the time of the check cancels it for that boot.

The manifest contains a dotted numeric `version`, an HTTPS firmware `url` and an optional boolean `force`. The image is downloaded only when the version policy permits it. The device restarts after a successful update. The update path relies on TLS certificate verification and does not implement a separate firmware signature check.

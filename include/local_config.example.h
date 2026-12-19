#pragma once

// Run python tools/configure.py or copy this file to local_config.h.
// Set a unique setup password. Enter the router credentials in the portal.
static constexpr char AP_SSID[] = "Scale-Setup";
static constexpr char AP_PASS[] = "";
static_assert(sizeof(AP_PASS) >= 9 && sizeof(AP_PASS) <= 64,
              "Set an 8-63 character setup password in include/local_config.h");

// Leave these endpoints empty for standalone operation.
static constexpr char DEVICE_NAME[] = "scale-01";
static constexpr char SERVER_BASE_URL[] = "";
static constexpr char MANIFEST_URL[] = "";

// PEM-encoded root CA certificate(s) for the configured HTTPS services.
static constexpr char ROOT_CA[] = "";

#pragma once

// Start a background task that tries to connect STA and keeps NET_UP updated.
// Load station credentials from NVS or start the setup portal.
void wifi_start();

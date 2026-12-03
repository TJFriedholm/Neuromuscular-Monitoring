#pragma once

#include "esp_err.h"

namespace board_controls {

// First application operation: preload both stimulator lines LOW, configure
// them as outputs, then acquire VO4 at 3.3 V. The LDO handle is retained for
// the application's lifetime; SD must never lower this bank to 1.8 V.
// On failure the caller must stop before display, buses, drivers or console.
// This is output disable, not an HV power switch or electrical verification.
esp_err_t initialize_inactive();

}  // namespace board_controls

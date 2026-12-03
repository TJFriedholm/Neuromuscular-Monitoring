// Host-only headless rendering; no SDL, BSP, simulated patient or hardware.
#include "../../sim/lv_conf.h"
#undef LV_MEM_SIZE
#define LV_MEM_SIZE (8 * 1024 * 1024U)

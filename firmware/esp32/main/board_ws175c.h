#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "driver/i2c_master.h"

void ws175c_start(void);
i2c_master_bus_handle_t ws175c_bus(void);
bool ws175c_amplifier(bool on);
bool ws175c_on_battery(void);
int ws175c_charge(bool *charging);
bool ws175c_short_press(int64_t duration_ms);
bool ws175c_take_mute(void);

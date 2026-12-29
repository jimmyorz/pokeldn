#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "driver/i2c_master.h"

i2c_master_bus_handle_t ws175c_bus(void);
bool ws175c_amplifier(bool on);
int ws175c_charge(bool *charging);
void ws175c_sound_result(bool available, bool muted);
bool ws175c_show_battery(void);
const char *ws175c_prompt(void);
bool ws175c_take_mute(void);

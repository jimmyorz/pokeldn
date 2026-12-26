#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "driver/i2c_master.h"

void ws175c_start(void);
i2c_master_bus_handle_t ws175c_bus(void);
bool ws175c_amplifier(bool on);
bool ws175c_on_battery(void);
int ws175c_charge(bool *charging);
/* Sample the debounced BOOT level. Only a short release sends BUTTON. */
bool ws175c_button(bool pressed, int64_t now_ms);
void ws175c_sound_result(bool available, bool muted);
bool ws175c_show_battery(void);
bool ws175c_update_prompt(void);
const char *ws175c_prompt(void);
bool ws175c_take_mute(void);

#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Optional board controls outside panel_init. Most boards use the debounced
   press edge and need neither early power setup nor a display override. */
#ifdef POKELDN_DISPLAY_WS175C
void board_controls_start(void);
bool board_button_event(bool pressed, bool changed, int64_t now_ms);
bool board_usb_detached(bool was_detached);
bool board_update_prompt(void);
#else
static inline void board_controls_start(void) {}
static inline bool board_button_event(bool pressed, bool changed, int64_t now_ms)
{
    (void)now_ms;
    return changed && pressed;
}
static inline bool board_usb_detached(bool was_detached)
{
    (void)was_detached;
    return false;
}
static inline bool board_update_prompt(void) { return false; }
#endif

#if POKELDN_TOUCH_DISTRIBUTION
uint32_t board_touch_wakes(bool off);
#else
static inline uint32_t board_touch_wakes(bool off) { (void)off; return 0; }
#endif

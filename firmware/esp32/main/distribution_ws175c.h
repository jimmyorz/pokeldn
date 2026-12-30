#pragma once
#include <stdbool.h>
#include "esp_err.h"

enum ws_page { WS_HOME, WS_STARTING, WS_LIVE, WS_EMPTY, WS_ERROR };
enum ws_page ws175c_page(void);
void ws175c_distribution_init(void);
void ws175c_distribution_ready(bool ready);
void ws175c_distribution_poll(void);

/* A successful begin holds the same mutex as a swipe until host_end.
   A host start is only valid inside that critical section. */
bool ws175c_host_begin(bool takeover);
esp_err_t ws175c_host_start(void);
void ws175c_host_end(void);

/* Radio snapshots are atomic. Start and stop require the mutex. */
bool ws175c_radio_idle(void);
bool ws175c_radio_running(void);
esp_err_t ws175c_radio_start(bool local);
bool ws175c_radio_stop(bool local, bool live);

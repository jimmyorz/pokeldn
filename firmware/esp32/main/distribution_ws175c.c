/* The wire reader and app_main share the radio. Only the display reads the
   page without the lock. Never persist it or resume a previous session. */
#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "distribution_ws175c.h"
#include "touch_ws175c.h"

static SemaphoreHandle_t turn;
static atomic_int page;
static bool ready;

void ws175c_distribution_init(void)
{
    turn = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(turn ? ESP_OK : ESP_ERR_NO_MEM);
}

enum ws_page ws175c_page(void) { return atomic_load(&page); }

static void home(void)
{
    ws175c_take_swipe();
    atomic_store(&page, WS_HOME);
}

void ws175c_distribution_ready(bool display_ready)
{
    xSemaphoreTake(turn, portMAX_DELAY);
    home();   /* discard swipes during panel initialization */
    ready = display_ready;
    xSemaphoreGive(turn);
}

static esp_err_t start(bool local)
{
    if (!ready || !ws175c_radio_idle()) return ESP_ERR_INVALID_STATE;
    ws175c_take_swipe();
    atomic_store(&page, WS_STARTING);
    esp_err_t result = ws175c_radio_start(local);
    atomic_store(&page, result == ESP_OK ? WS_LIVE :
                        result == ESP_ERR_NOT_FOUND ? WS_EMPTY : WS_ERROR);
    return result;
}

static bool leave(bool local)
{
    if (!ws175c_radio_stop(local, ws175c_page() == WS_LIVE)) return false;
    home();
    return true;
}

bool ws175c_host_begin(bool takeover)
{
    xSemaphoreTake(turn, portMAX_DELAY);
    if (!takeover) return true;
    if (ws175c_page() == WS_HOME) {
        ws175c_take_swipe();
        return true;
    }
    if (leave(false)) return true;
    xSemaphoreGive(turn);
    return false;
}

esp_err_t ws175c_host_start(void) { return start(false); }
void ws175c_host_end(void) { xSemaphoreGive(turn); }

void ws175c_distribution_poll(void)
{
    if (!ws175c_swipe_pending() && (ws175c_page() != WS_LIVE || ws175c_radio_running())) return;
    xSemaphoreTake(turn, portMAX_DELAY);
    if (ws175c_page() == WS_LIVE && !ws175c_radio_running()) {
        /* A worker may fail after the access point has started. */
        if (ws175c_radio_stop(false, true)) atomic_store(&page, WS_ERROR);
    } else if (ws175c_take_swipe()) {
        if (ws175c_page() == WS_HOME) start(true);
        else leave(true);
    }
    xSemaphoreGive(turn);
}

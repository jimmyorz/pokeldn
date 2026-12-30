/* CST9217 single-contact reports on the shared board bus. Keep I2C out of
   the interrupt, the radio loop and the panel refresh path. */
#include <stdatomic.h>
#include <stdlib.h>
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "board_controls.h"
#include "board_ws175c.h"
#include "touch_ws175c.h"

#define TP_INT 11
#define TP_RST 2

static i2c_master_dev_handle_t touch;
static atomic_bool dark, wake, swipe;

static void sample(const uint8_t *data, int64_t ms)
{
    static bool down, ignore;
    static int x0, y0, dx;
    static int64_t start, cooldown;
    if (!data || data[6] != 0xab) {
        if (down) ignore = true;
        return;
    }
    unsigned count = data[5] & 0x7f;
    if (count > 1) {
        down = ignore = true;
        return;
    }
    if (count && (data[0] & 15) == 6) {
        int x = (data[1] << 4) | (data[3] >> 4);
        int y = (data[2] << 4) | (data[3] & 15);
        if (!down) {
            down = true;
            x0 = x;
            y0 = y;
            start = ms;
            ignore = atomic_load(&dark) || ms < cooldown;
            atomic_store(&wake, true);
        }
        if (x >= 466 || y >= 466 || abs(y - y0) > 60) ignore = true;
        dx = x - x0;
        return;
    }
    if (down && !ignore && abs(dx) >= 100 && ms - start >= 100 && ms - start <= 800) {
        cooldown = ms + 500;
        atomic_store(&swipe, true);
    }
    down = false;
}

static void interrupt(void *task)
{
    BaseType_t higher = pdFALSE;
    vTaskNotifyGiveFromISR((TaskHandle_t)task, &higher);
    if (higher) portYIELD_FROM_ISR();
}

static void reader(void *unused)
{
    const uint8_t reg[] = {0xd0, 0x00};
    uint8_t data[10];
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        esp_err_t err = i2c_master_transmit(touch, reg, sizeof(reg), 20);
        if (err == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(2) + 1);
            err = i2c_master_receive(touch, data, sizeof(data), 20);
        }
        sample(err == ESP_OK ? data : NULL, esp_timer_get_time() / 1000);
    }
}

void ws175c_touch_start(void)
{
    i2c_master_bus_handle_t bus = ws175c_bus();
    if (!bus) return;
    const gpio_config_t pin = {
        .pin_bit_mask = 1ULL << TP_INT, .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE, .intr_type = GPIO_INTR_NEGEDGE,
    };
    if (gpio_config(&pin) != ESP_OK || gpio_set_direction(TP_RST, GPIO_MODE_OUTPUT) != ESP_OK) return;
    gpio_set_level(TP_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10) + 1);
    gpio_set_level(TP_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(50) + 1);
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x5a, .scl_speed_hz = 100000,
    };
    esp_err_t r = gpio_install_isr_service(0);
    if (r != ESP_OK && r != ESP_ERR_INVALID_STATE) return;
    if (i2c_master_probe(bus, cfg.device_address, 30) != ESP_OK ||
        i2c_master_bus_add_device(bus, &cfg, &touch) != ESP_OK) return;
    TaskHandle_t task;
    if (xTaskCreate(reader, "ws-touch", 3072, NULL, 2, &task) != pdPASS) {
        i2c_master_bus_rm_device(touch);
        return;
    }
    if (gpio_isr_handler_add(TP_INT, interrupt, task) != ESP_OK) {
        vTaskDelete(task);
        i2c_master_bus_rm_device(touch);
    }
}

/* The scene compares cumulative counts. The reader ignores the entire
   gesture if the contact began in the dark. */
uint32_t board_touch_wakes(bool off)
{
    static uint32_t touches;   /* display task only */
    atomic_store(&dark, off);
    if (atomic_exchange(&wake, false)) ++touches;
    return touches;
}

bool ws175c_take_swipe(void) { return atomic_exchange(&swipe, false); }
bool ws175c_swipe_pending(void) { return atomic_load(&swipe); }

/* Waveshare 1.75C, CO5300 in 1-1-4 mode. Coordinates include the six hidden
   columns used by Waveshare's 01_HelloWorld example. */
#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "board_ws175c.h"
#if POKELDN_TOUCH_DISTRIBUTION
#include "distribution_ws175c.h"
#endif
#include "panel.h"
#include "scene.h"
#include "screen.h"

#define SIDE 466
#define RESET_PIN 1
#define SCALE 3
#define WIDTH (SCREEN_W * SCALE)
#define HEIGHT (SCREEN_H * SCALE)
#define LEFT ((SIDE - WIDTH) / 2)
#define TOP ((SIDE - HEIGHT) / 2)
#define RGB SCREEN_LIT_RGB
#define BLUE565 (((RGB >> 8) & 0xf800) | ((RGB >> 5) & 0x07e0) | ((RGB >> 3) & 31))

static spi_device_handle_t lcd;
static DMA_ATTR uint16_t pixels[SIDE * 4];
static uint8_t shown[SCREEN_BYTES], label[SCREEN_BYTES];
static bool valid;

static bool command(uint8_t reg, const void *data, size_t len)
{
    spi_transaction_t tx = {
        .cmd = 0x02, .addr = (uint32_t)reg << 8, .length = len * 8, .tx_buffer = data,
    };
    return spi_device_polling_transmit(lcd, &tx) == ESP_OK;
}

static bool set_reg(uint8_t reg, uint8_t value) { return command(reg, &value, 1); }

static bool range(uint8_t reg, int first, int count)
{
    int last = first + count - 1;
    const uint8_t bounds[] = {first >> 8, first & 255, last >> 8, last & 255};
    return command(reg, bounds, sizeof(bounds));
}

static bool send_rows(int x, int y, int w, int h)
{
    if (!range(0x2a, x + 6, w) || !range(0x2b, y, h)) return false;
    spi_transaction_t tx = {
        .cmd = 0x32, .addr = 0x002c00, .flags = SPI_TRANS_MODE_QIO,
        .length = w * h * 16, .tx_buffer = pixels,
    };
    return spi_device_polling_transmit(lcd, &tx) == ESP_OK;
}

bool panel_power(uint8_t power)
{
    if (power == SCENE_OFF) return command(0x28, NULL, 0);
    return set_reg(0x51, power == SCENE_DIM ? 16 : 128) && command(0x29, NULL, 0);
}

bool panel_init(void)
{
    const spi_bus_config_t bus = {
        .data0_io_num = 4, .data1_io_num = 5, .data2_io_num = 6, .data3_io_num = 7,
        .sclk_io_num = 38, .max_transfer_sz = sizeof(pixels), .flags = SPICOMMON_BUSFLAG_QUAD,
    };
    const spi_device_interface_config_t device = {
        .command_bits = 8, .address_bits = 24, .clock_speed_hz = 40000000,
        .spics_io_num = 12, .flags = SPI_DEVICE_HALFDUPLEX, .queue_size = 1,
    };
    if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK ||
        spi_bus_add_device(SPI2_HOST, &device, &lcd) != ESP_OK) return false;
    gpio_set_direction(RESET_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(RESET_PIN, 0);
    vTaskDelay(pdMS_TO_TICKS(200));
    gpio_set_level(RESET_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(200));
    if (!command(0x11, NULL, 0)) return false;
    vTaskDelay(pdMS_TO_TICKS(120));
    if (!set_reg(0xfe, 0) || !set_reg(0xc4, 0x80) || !set_reg(0x3a, 0x55) ||
        !set_reg(0x53, 0x20) || !set_reg(0x58, 0) || !set_reg(0x36, 0)) return false;
    memset(pixels, 0, sizeof(pixels));
    for (int y = 0; y < SIDE; y += 2)
        if (!send_rows(0, y, SIDE, 2)) return false;
    valid = false;
    return panel_power(SCENE_ON);
}

/* Keep QSPI windows even on both axes. Pad the centered image by one black
   pixel per edge, then send four rows at a time. */
static bool draw(const uint8_t *frame, int top, int height)
{
    const int stride = WIDTH + 2;
    for (int row = 0; row < height + 2; row += 4) {
        int n = height + 2 - row;
        if (n > 4) n = 4;
        memset(pixels, 0, n * stride * sizeof(*pixels));
        for (int i = 0; i < n; ++i) {
            int y = row + i - 1;
            if (y < 0 || y >= height) continue;
            uint16_t *out = pixels + i * stride + 1;
            for (int x = 0; x < SCREEN_W; ++x) {
                uint16_t c = fb_get(frame, x, y / SCALE) ? __builtin_bswap16(BLUE565) : 0;
                for (int j = 0; j < SCALE; ++j) *out++ = c;
            }
        }
        if (!send_rows(LEFT - 1, top - 1 + row, stride, n)) return false;
    }
    return true;
}

static void battery(void)
{
    static int64_t next;
    static char last[16], charge[12];
    const int64_t now = esp_timer_get_time();
    const char *text = ws175c_prompt();
    if (text) {
        next = 0;   /* restore a fresh reading when the prompt expires */
    } else {
        if (now >= next) {
            next = now + 2000000;
            bool charging;
            int percent = ws175c_charge(&charging);
            bool low = !charging && percent >= 0 && percent <= 10;
            charge[0] = 0;
            if (percent >= 0 && (ws175c_show_battery() || low))
                snprintf(charge, sizeof(charge), "%s%u%%", charging ? "+" : low ? "!" : "",
                         (unsigned)(uint8_t)percent);
        }
        text = charge;
    }
    if (!strcmp(last, text)) return;
    fb_clear(label);
    if (*text) fb_text(label, (SCREEN_W - fb_text_width(text, 1)) / 2, 0, text);
    if (draw(label, 71, 24)) snprintf(last, sizeof(last), "%s", text);
}

#if POKELDN_TOUCH_DISTRIBUTION
/* Two small bands outside the original frame. Keep the stored gift's
   artwork, name and delivery animation in the centre. */
static void navigation(enum ws_page page)
{
    static int last = -1;
    if (last == (int)page) return;
    fb_clear(label);
    if (page != WS_HOME) {
        const char *title = "Auto Distribution";
        fb_text(label, (SCREEN_W - fb_text_width(title, 1)) / 2, 0, title);
    }
    if (!draw(label, 105, 24)) return;
    fb_clear(label);
    if (page == WS_LIVE) {
        const char *status = "Broadcasting";
        fb_text(label, (SCREEN_W - fb_text_width(status, 1)) / 2, 0, status);
    }
    fb_circle(label, 59, 14, 2, page == WS_HOME, true);
    fb_circle(label, 69, 14, 2, page != WS_HOME, true);
    if (draw(label, 343, 54)) last = page;
}

#endif

void panel_present(const uint8_t *frame)
{
    battery();
#if POKELDN_TOUCH_DISTRIBUTION
    enum ws_page page = ws175c_page();
    navigation(page);
    if (page != WS_HOME && page != WS_LIVE) {
        const char *msg = page == WS_EMPTY ? "No Gift Stored" :
                          page == WS_ERROR ? "Start Failed" : "Starting...";
        fb_clear(label);
        fb_text(label, (SCREEN_W - fb_text_width(msg, 1)) / 2, 28, msg);
        frame = label;
    }
#endif
    if (valid && !memcmp(frame, shown, sizeof(shown))) return;
    valid = draw(frame, TOP, HEIGHT);
    if (valid) memcpy(shown, frame, sizeof(shown));
}

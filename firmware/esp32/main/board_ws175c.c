/* Waveshare ESP32-S3-Touch-AMOLED-1.75C. The AXP2101 and ES8311 share I2C.
   Leave the PMU's rail, charger, power key and battery detection settings alone. */
#include <stdatomic.h>
#include "driver/gpio.h"
#include "esp_timer.h"
#include "nvs.h"
#include "board_controls.h"
#include "board_ws175c.h"
#if POKELDN_TOUCH_DISTRIBUTION
#include "touch_ws175c.h"
#endif

#define PA 46

static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t pmu;
enum { WS_NONE, WS_SOUND, WS_BATTERY };
static atomic_int preview, pending;
static bool show_battery = true;
static const char *result, *prompt;
static int64_t result_until;

void board_controls_start(void)
{
    nvs_handle_t nvs;
    uint8_t value;
    show_battery = true;
    if (nvs_open("ws175c", NVS_READONLY, &nvs) == ESP_OK) {
        if (nvs_get_u8(nvs, "show_battery", &value) == ESP_OK) show_battery = value != 0;
        nvs_close(nvs);
    }
    gpio_set_level(PA, 0);
    gpio_set_direction(PA, GPIO_MODE_OUTPUT);
    const i2c_master_bus_config_t config = {
        .i2c_port = -1, .sda_io_num = 15, .scl_io_num = 14, .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true,
    };
    const i2c_device_config_t axp = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x34, .scl_speed_hz = 100000,
    };
    if (i2c_new_master_bus(&config, &bus) == ESP_OK)
        i2c_master_bus_add_device(bus, &axp, &pmu);
#if POKELDN_TOUCH_DISTRIBUTION
    ws175c_touch_start();
#endif
}

i2c_master_bus_handle_t ws175c_bus(void) { return bus; }

bool ws175c_amplifier(bool on) { return gpio_set_level(PA, on) == ESP_OK; }

static bool read_pmu(uint8_t reg, uint8_t *out, size_t size)
{
    return pmu && i2c_master_transmit_receive(pmu, &reg, 1, out, size, 30) == ESP_OK;
}

bool board_usb_detached(bool was_detached)
{
    /* VBUS may return on a charger. Only new USB frames prove a host is back. */
    if (was_detached) return true;
    uint8_t status;
    return read_pmu(0, &status, 1) && (status & 0x28) == 0x08; /* battery present, no good VBUS */
}

int ws175c_charge(bool *charging)
{
    uint8_t status[2], percent;
    *charging = false;
    if (!read_pmu(0, status, 2) || !(status[0] & 8) ||
        !read_pmu(0xa4, &percent, 1) || percent > 100) return -1;
    *charging = (status[1] >> 5) == 1;
    return percent;
}

/* The LED task samples BOOT. Leave NVS and all panel state to the display task. */
bool board_button_event(bool pressed, bool changed, int64_t now_ms)
{
    static int64_t down_ms;
    if (!pressed && !changed) return false;
    if (changed && pressed) {
        down_ms = now_ms;
        return false;
    }
    const int64_t held = now_ms - down_ms;
    const int action = held >= 4000 ? WS_BATTERY : held >= 2000 ? WS_SOUND : WS_NONE;
    if (pressed) {
        if (atomic_load(&preview) != action) atomic_store(&preview, action);
        return false;
    }
    atomic_store(&preview, WS_NONE);
    if (action != WS_NONE) atomic_store(&pending, action);
    return action == WS_NONE;
}

static bool take(int action)
{
    return atomic_compare_exchange_strong(&pending, &action, WS_NONE);
}

bool ws175c_take_mute(void) { return take(WS_SOUND); }
bool ws175c_show_battery(void) { return show_battery; }

static void notify(const char *text)
{
    result = text;
    result_until = esp_timer_get_time() + 2000000;
}

void ws175c_sound_result(bool available, bool muted)
{
    notify(!available ? "Sound N/A" : muted ? "Sound OFF" : "Sound ON");
}

static const char *current_prompt(void)
{
    if (take(WS_BATTERY)) {
        nvs_handle_t nvs;
        bool saved = false;
        if (nvs_open("ws175c", NVS_READWRITE, &nvs) == ESP_OK) {
            saved = nvs_set_u8(nvs, "show_battery", !show_battery) == ESP_OK &&
                    nvs_commit(nvs) == ESP_OK;
            nvs_close(nvs);
        }
        if (saved) show_battery = !show_battery;
        notify(!saved ? "Save failed" : show_battery ? "Battery ON" : "Battery OFF");
    }
    switch (atomic_load(&preview)) {
    case WS_SOUND: return "Sound ON/OFF";
    case WS_BATTERY: return "Battery ON/OFF";
    default: return esp_timer_get_time() < result_until ? result : NULL;
    }
}

bool board_update_prompt(void)
{
    prompt = current_prompt();
    return prompt != NULL;
}

const char *ws175c_prompt(void) { return prompt; }

/* Waveshare ESP32-S3-Touch-AMOLED-1.75C. The AXP2101 and ES8311 share I2C.
   Leave the PMU's rail, charger, power key and battery detection settings alone. */
#include <stdatomic.h>
#include "driver/gpio.h"
#include "board_ws175c.h"

#define PA 46

static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t pmu;
static atomic_bool mute_requested;

void ws175c_start(void)
{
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
}

i2c_master_bus_handle_t ws175c_bus(void) { return bus; }

bool ws175c_amplifier(bool on) { return gpio_set_level(PA, on) == ESP_OK; }

static bool read_pmu(uint8_t reg, uint8_t *out, size_t size)
{
    return pmu && i2c_master_transmit_receive(pmu, &reg, 1, out, size, 30) == ESP_OK;
}

bool ws175c_on_battery(void)
{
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

/* Let the display task write NVS, outside the button sampling loop. */
bool ws175c_short_press(int64_t duration_ms)
{
    if (duration_ms < 2000) return true;
    atomic_store(&mute_requested, true);
    return false;
}

bool ws175c_take_mute(void) { return atomic_exchange(&mute_requested, false); }

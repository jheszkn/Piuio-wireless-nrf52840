#include <zephyr/kernel.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/drivers/clock_control/nrf_clock_control.h>
#include <zephyr/drivers/gpio.h>
#include <esb.h>
#include <string.h>

#include "pad_protocol.h"

static const struct device *gpio_devs[2];
static struct esb_payload rx_payload;
static volatile uint16_t current_mask = 0;
static volatile int64_t last_rx_ms = 0;

static void apply_outputs(uint16_t mask)
{
    for (size_t i = 0; i < PAD_NUM_PINS; i++) {
        int pressed = (mask & (1U << i)) ? 1 : 0;
        // PicoFX es activo a LOW: 0 = pulsado, 1 = suelto
        gpio_pin_set_raw(gpio_devs[PAD_PINS[i].port], PAD_PINS[i].pin, pressed ? 0 : 1);
    }
}

static int clocks_start(void)
{
    int err;
    struct onoff_manager *clk_mgr = z_nrf_clock_control_get_onoff(CLOCK_CONTROL_NRF_SUBSYS_HF);
    struct onoff_client clk_cli;

    sys_notify_init_spinwait(&clk_cli.notify);
    err = onoff_request(clk_mgr, &clk_cli);
    if (err < 0) {
        return err;
    }

    int res;
    while (sys_notify_fetch_result(&clk_cli.notify, &res) == -EAGAIN) {
        k_busy_wait(10);
    }
    return 0;
}

static void on_esb_event(struct esb_evt const *event)
{
    if (event->evt_id != ESB_EVENT_RX_RECEIVED) {
        return;
    }

    while (esb_read_rx_payload(&rx_payload) == 0) {
        if (rx_payload.length == sizeof(struct pad_packet)) {
            struct pad_packet pkt;
            memcpy(&pkt, rx_payload.data, sizeof(pkt));
            current_mask = pkt.mask;
            last_rx_ms = k_uptime_get();
            apply_outputs(pkt.mask);
        }
    }
}

static int esb_init_rx(void)
{
    static const uint8_t base_addr_0[4] = {0xE7, 0xE7, 0xE7, 0xE7};
    static const uint8_t base_addr_1[4] = {0xC2, 0xC2, 0xC2, 0xC2};
    static const uint8_t addr_prefix[8] = {0xE7, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8};

    struct esb_config config = ESB_DEFAULT_CONFIG;
    config.protocol = ESB_PROTOCOL_ESB_DPL;
    config.mode = ESB_MODE_PRX;
    config.bitrate = ESB_BITRATE_2MBPS;
    config.event_handler = on_esb_event;
    config.selective_auto_ack = true;

    int err = esb_init(&config);
    if (err) {
        return err;
    }

    err = esb_set_rf_channel(PAD_ESB_RF_CHANNEL);
    if (err) {
        return err;
    }

    err = esb_set_base_address_0(base_addr_0);
    if (err) {
        return err;
    }

    err = esb_set_base_address_1(base_addr_1);
    if (err) {
        return err;
    }

    err = esb_set_prefixes(addr_prefix, 8);
    if (err) {
        return err;
    }

    return esb_start_rx();
}

int main(void)
{
    gpio_devs[0] = DEVICE_DT_GET(DT_NODELABEL(gpio0));
    gpio_devs[1] = DEVICE_DT_GET(DT_NODELABEL(gpio1));

    if (!device_is_ready(gpio_devs[0]) || !device_is_ready(gpio_devs[1])) {
        return -1;
    }

    for (size_t i = 0; i < PAD_NUM_PINS; i++) {
        gpio_pin_configure(gpio_devs[PAD_PINS[i].port], PAD_PINS[i].pin,
                           GPIO_OUTPUT_HIGH);
    }

    if (clocks_start() != 0 || esb_init_rx() != 0) {
        return -1;
    }

    while (1) {
        if (current_mask != 0 && (k_uptime_get() - last_rx_ms) > PAD_FAILSAFE_TIMEOUT_MS) {
            current_mask = 0;
            apply_outputs(0);
        }
        k_msleep(5);
    }

    return 0;
}

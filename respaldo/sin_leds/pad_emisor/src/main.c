#include <zephyr/kernel.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/drivers/clock_control/nrf_clock_control.h>
#include <zephyr/drivers/gpio.h>
#include <esb.h>
#include <string.h>

#include "pad_protocol.h"

static const struct device *gpio_devs[2];

static struct esb_payload tx_payload = ESB_CREATE_PAYLOAD(0);
static uint16_t seq_counter = 0;

static volatile bool tx_ok = false;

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
    int64_t deadline = k_uptime_get() + 100;
    while (sys_notify_fetch_result(&clk_cli.notify, &res) == -EAGAIN) {
        if (k_uptime_get() > deadline) {
            break;
        }
        k_busy_wait(10);
    }

    if ((NRF_CLOCK->HFCLKSTAT & (CLOCK_HFCLKSTAT_SRC_Msk | CLOCK_HFCLKSTAT_STATE_Msk)) !=
        (CLOCK_HFCLKSTAT_SRC_Msk | CLOCK_HFCLKSTAT_STATE_Msk)) {
        NRF_CLOCK->EVENTS_HFCLKSTARTED = 0;
        NRF_CLOCK->TASKS_HFCLKSTART = 1;
        while (NRF_CLOCK->EVENTS_HFCLKSTARTED == 0) {
            k_busy_wait(10);
        }
    }
    return 0;
}

static void on_esb_event(struct esb_evt const *event)
{
    if (event->evt_id == ESB_EVENT_TX_SUCCESS) {
        tx_ok = true;
    } else if (event->evt_id == ESB_EVENT_TX_FAILED) {
        tx_ok = false;
    }
}

static int esb_init_tx(void)
{
    static const uint8_t base_addr_0[4] = {0xE7, 0xE7, 0xE7, 0xE7};
    static const uint8_t base_addr_1[4] = {0xC2, 0xC2, 0xC2, 0xC2};
    static const uint8_t addr_prefix[8] = {0xE7, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8};

    struct esb_config config = ESB_DEFAULT_CONFIG;
    config.protocol = ESB_PROTOCOL_ESB_DPL;
    config.mode = ESB_MODE_PTX;
    config.bitrate = ESB_BITRATE_2MBPS;
    config.retransmit_delay = 600;
    config.retransmit_count = 3;
    config.event_handler = on_esb_event;
    config.selective_auto_ack = false;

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

    return esb_set_prefixes(addr_prefix, 8);
}

static uint16_t read_raw_mask(void)
{
    uint16_t mask = 0;
    for (size_t i = 0; i < PAD_NUM_PINS; i++) {
        int val = gpio_pin_get_raw(gpio_devs[PAD_PINS[i].port], PAD_PINS[i].pin);
        if (val == 0) {
            mask |= (uint16_t)(1U << i);
        }
    }
    if (gpio_pin_get_raw(gpio_devs[PAD_CAB_PINS[0].port], PAD_CAB_PINS[0].pin) == 0) {
        mask |= (uint16_t)(1U << PAD_CAB_BIT_SERVICE);
    }
    if (gpio_pin_get_raw(gpio_devs[PAD_CAB_PINS[1].port], PAD_CAB_PINS[1].pin) == 0) {
        mask |= (uint16_t)(1U << PAD_CAB_BIT_TEST);
    }
    return mask;
}

static void send_packet(uint16_t mask)
{
    struct pad_packet pkt = {
        .mask = mask,
        .seq = ++seq_counter,
    };

    tx_payload.length = sizeof(pkt);
    tx_payload.pipe = 0;
    tx_payload.noack = false;
    memcpy(tx_payload.data, &pkt, sizeof(pkt));

    esb_flush_tx();
    esb_write_payload(&tx_payload);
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
                           GPIO_INPUT | GPIO_PULL_UP);
    }
    for (size_t i = 0; i < PAD_NUM_CAB_PINS; i++) {
        gpio_pin_configure(gpio_devs[PAD_CAB_PINS[i].port], PAD_CAB_PINS[i].pin,
                           GPIO_INPUT | GPIO_PULL_UP);
    }

    gpio_pin_configure(gpio_devs[0], 15, GPIO_OUTPUT_ACTIVE);

    if (clocks_start() != 0 || esb_init_tx() != 0) {
        return -1;
    }

    uint16_t stable_mask = 0;
    uint16_t last_raw_mask = 0;
    uint32_t last_change_cyc = k_cycle_get_32();
    int64_t last_send_ms = k_uptime_get();
    int led_state = 1;

    while (1) {
        uint32_t now_cyc = k_cycle_get_32();
        uint16_t raw = read_raw_mask();

        if (raw != last_raw_mask) {
            last_raw_mask = raw;
            last_change_cyc = now_cyc;
        } else {
            uint32_t elapsed_us = k_cyc_to_us_floor32(now_cyc - last_change_cyc);
            if (elapsed_us >= PAD_DEBOUNCE_US && raw != stable_mask) {
                stable_mask = raw;
                send_packet(stable_mask);
                last_send_ms = k_uptime_get();
            }
        }

        int64_t now_ms = k_uptime_get();
        if ((now_ms - last_send_ms) >= PAD_HEARTBEAT_MS) {
            send_packet(stable_mask);
            last_send_ms = now_ms;
            if (tx_ok) {
                led_state ^= 1;
                gpio_pin_set_raw(gpio_devs[0], 15, led_state);
            } else {
                gpio_pin_set_raw(gpio_devs[0], 15, 0);
            }
        }

        k_busy_wait(200); // Escaneo a ~5000 Hz para mínima latencia
    }

    return 0;
}

#include <zephyr/kernel.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/drivers/clock_control/nrf_clock_control.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/led_strip.h>
#include <zephyr/sys/util.h>
#include <zephyr/usb/usb_device.h>
#include <esb.h>
#include <string.h>

#include "pad_protocol.h"

#define PIUIO_VENDOR_REQ 0xAE
#define PIUIO_DIAG_REQ   0xAF
#define PIUIO_MSG_SIZE   8

static const struct device *gpio_devs[2];
static const struct device *strip = DEVICE_DT_GET(DT_ALIAS(led_strip));
static struct led_rgb pixels[RX_WS2812_TOTAL_LEDS];
static struct esb_payload rx_payload;
static struct esb_payload ack_payload = ESB_CREATE_PAYLOAD(0);

static volatile uint16_t current_mask = 0;
static volatile uint16_t last_seq = 0;
static volatile uint16_t rx_count = 0;
static volatile int64_t last_rx_ms = 0;
static volatile bool ack_dirty = true;
static volatile bool cab_lamps_dirty = true;
static volatile int8_t diag_clk_err = -99;
static volatile int8_t diag_esb_err = -99;

static const struct led_rgb HALO_PALETTE[] = {
    { .r = 110, .g =   0, .b = 180 }, // Morado
    { .r =   0, .g = 150, .b = 170 }, // Cian
    { .r = 180, .g =  65, .b =   0 }, // Naranja
    { .r = 180, .g =  20, .b =  90 }, // Rosa
    { .r = 170, .g =   0, .b =   0 }, // Rojo
};
static const struct led_rgb COLOR_OFF = { .r = 0, .g = 0, .b = 0 };

static uint32_t rng_state = 0x12345678U;
static bool prev_bass_on = false;
static uint8_t bass_color_idx[RX_WS2812_NUM_GROUPS] = {0, 1, 2, 3};

static uint8_t next_halo_color(uint8_t prev_idx)
{
    rng_state ^= k_cycle_get_32();
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    uint8_t n = (uint8_t)ARRAY_SIZE(HALO_PALETTE);
    uint8_t idx = (uint8_t)(rng_state % n);
    if (idx == prev_idx) {
        idx = (uint8_t)((idx + 1U) % n);
    }
    return idx;
}

static uint8_t diag_buf[8] = {0};

static uint8_t piuio_in_buf[PIUIO_MSG_SIZE] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};
static uint8_t piuio_out_buf[PIUIO_MSG_SIZE] = {0};

// Pines de cabina en el receptor USB (junto al PC): Service, Test, Coin, Clear
static const struct pad_pin_def CAB_IN_PINS[] = {
    {0, 17, "Service (D2)"}, // Byte 1, bit 1
    {0, 20, "Test (D3)"},    // Byte 1, bit 6
    {0, 22, "Coin (D4)"},    // Byte 1, bit 2
    {0, 24, "Clear (D5)"},   // Byte 1, bit 7
};

// Luces locales opcionales en el receptor (cabina): Bass, Halo L1/L2/R1/R2
static const struct pad_pin_def CAB_OUT_PINS[] = {
    {1,  0, "Bass (D6)"},    // out[1] bit 2
    {0, 11, "Halo L1 (D7)"}, // out[3] bit 2
    {1,  4, "Halo L2 (D8)"}, // out[3] bit 1
    {1,  6, "Halo R1 (D9)"}, // out[3] bit 0
    {0, 29, "Halo R2 (A2)"}, // out[2] bit 7
};

struct piuio_usb_desc {
    struct usb_if_descriptor if0;
} __packed;

USBD_CLASS_DESCR_DEFINE(primary, 0) struct piuio_usb_desc piuio_desc = {
    .if0 = {
        .bLength = sizeof(struct usb_if_descriptor),
        .bDescriptorType = USB_DESC_INTERFACE,
        .bInterfaceNumber = 0,
        .bAlternateSetting = 0,
        .bNumEndpoints = 0,
        .bInterfaceClass = USB_BCC_VENDOR,
        .bInterfaceSubClass = 0x00,
        .bInterfaceProtocol = 0x00,
        .iInterface = 0,
    },
};

static uint16_t get_effective_mask(void)
{
    uint16_t mask = current_mask;
    if (mask != 0 && (k_uptime_get() - last_rx_ms) > PAD_FAILSAFE_TIMEOUT_MS) {
        current_mask = 0;
        return 0;
    }
    return mask;
}

static uint8_t read_cab_byte(uint16_t mask)
{
    uint8_t b = 0xFF;
    if (gpio_pin_get_raw(gpio_devs[CAB_IN_PINS[0].port], CAB_IN_PINS[0].pin) == 0 ||
        (mask & (1U << PAD_CAB_BIT_SERVICE))) {
        b &= ~(1U << 1); // Service
    }
    if (gpio_pin_get_raw(gpio_devs[CAB_IN_PINS[1].port], CAB_IN_PINS[1].pin) == 0 ||
        (mask & (1U << PAD_CAB_BIT_TEST))) {
        b &= ~(1U << 6); // Test
    }
    if (gpio_pin_get_raw(gpio_devs[CAB_IN_PINS[2].port], CAB_IN_PINS[2].pin) == 0) {
        b &= ~(1U << 2); // Coin
    }
    if (gpio_pin_get_raw(gpio_devs[CAB_IN_PINS[3].port], CAB_IN_PINS[3].pin) == 0) {
        b &= ~(1U << 7); // Clear
    }
    return b;
}

static void update_rx_ws2812(void)
{
    if (!device_is_ready(strip)) {
        return;
    }

    bool bass_on = (piuio_out_buf[1] & (1U << 2)) != 0;
    if (bass_on && !prev_bass_on) {
        for (size_t g = 0; g < RX_WS2812_NUM_GROUPS; g++) {
            bass_color_idx[g] = next_halo_color(bass_color_idx[g]);
        }
    }
    prev_bass_on = bass_on;

    size_t idx = 0;
    for (size_t g = 0; g < RX_WS2812_NUM_GROUPS; g++) {
        struct led_rgb c = bass_on ? HALO_PALETTE[bass_color_idx[g]] : COLOR_OFF;
        for (size_t k = 0; k < RX_WS2812_LEDS_PER_GROUP; k++) {
            pixels[idx++] = c;
        }
    }

    led_strip_update_rgb(strip, pixels, RX_WS2812_TOTAL_LEDS);
}

static void apply_cab_outputs(const uint8_t *out)
{
    gpio_pin_set_raw(gpio_devs[CAB_OUT_PINS[0].port], CAB_OUT_PINS[0].pin, (out[1] & (1U << 2)) ? 1 : 0);
    gpio_pin_set_raw(gpio_devs[CAB_OUT_PINS[1].port], CAB_OUT_PINS[1].pin, (out[3] & (1U << 2)) ? 1 : 0);
    gpio_pin_set_raw(gpio_devs[CAB_OUT_PINS[2].port], CAB_OUT_PINS[2].pin, (out[3] & (1U << 1)) ? 1 : 0);
    gpio_pin_set_raw(gpio_devs[CAB_OUT_PINS[3].port], CAB_OUT_PINS[3].pin, (out[3] & (1U << 0)) ? 1 : 0);
    gpio_pin_set_raw(gpio_devs[CAB_OUT_PINS[4].port], CAB_OUT_PINS[4].pin, (out[2] & (1U << 7)) ? 1 : 0);
}

static void queue_lamp_ack(void)
{
    struct pad_ack_packet ack = {
        .p1_lamps = piuio_out_buf[0],
        .p2_lamps = piuio_out_buf[2],
        .cab_lamps = piuio_out_buf[1],
    };
    ack_payload.length = sizeof(ack);
    ack_payload.pipe = 0;
    memcpy(ack_payload.data, &ack, sizeof(ack));
    esb_write_payload(&ack_payload);
}

static int piuio_vendor_handle_req(struct usb_setup_packet *setup,
                                   int32_t *len, uint8_t **data)
{
    if (setup->bRequest == PIUIO_DIAG_REQ && usb_reqtype_is_to_host(setup)) {
        diag_buf[0] = (uint8_t)diag_clk_err;
        diag_buf[1] = (uint8_t)diag_esb_err;
        diag_buf[2] = (uint8_t)(rx_count & 0xFF);
        diag_buf[3] = (uint8_t)((rx_count >> 8) & 0xFF);
        diag_buf[4] = (uint8_t)(NRF_RADIO->STATE & 0xFF);
        diag_buf[5] = (uint8_t)(NRF_RADIO->FREQUENCY & 0xFF);
        diag_buf[6] = (uint8_t)(NRF_CLOCK->HFCLKSTAT & 0xFF);
        diag_buf[7] = (uint8_t)((NRF_CLOCK->HFCLKSTAT >> 16) & 0xFF);
        *data = diag_buf;
        *len = MIN(setup->wLength, (uint16_t)sizeof(diag_buf));
        return 0;
    }

    if (setup->bRequest != PIUIO_VENDOR_REQ) {
        return -ENOTSUP;
    }

    if (usb_reqtype_is_to_host(setup)) {
        uint16_t mask = get_effective_mask();

        memset(piuio_in_buf, 0xFF, sizeof(piuio_in_buf));
        /* Activo en bajo: bit = 0 cuando está pulsado, 1 cuando está suelto */
        piuio_in_buf[0] = (uint8_t)(0xFFU ^ (mask & 0x1FU));
        piuio_in_buf[1] = read_cab_byte(mask);
        piuio_in_buf[2] = (uint8_t)(0xFFU ^ ((mask >> 5) & 0x1FU));

        *data = piuio_in_buf;
        *len = MIN(setup->wLength, (uint16_t)sizeof(piuio_in_buf));
        return 0;
    }

    if (usb_reqtype_is_to_device(setup)) {
        if (*data != NULL && *len > 0) {
            size_t copy_len = MIN((size_t)*len, sizeof(piuio_out_buf));
            if (memcmp(piuio_out_buf, *data, copy_len) != 0) {
                memcpy(piuio_out_buf, *data, copy_len);
                ack_dirty = true;
                cab_lamps_dirty = true;
            }
            apply_cab_outputs(piuio_out_buf);
        }
        return 0;
    }

    return -ENOTSUP;
}

USBD_DEFINE_CFG_DATA(piuio_usb_cfg) = {
    .usb_device_description = NULL,
    .interface_descriptor = &piuio_desc.if0,
    .cb_usb_status = NULL,
    .interface = {
        .class_handler = NULL,
        .custom_handler = NULL,
        .vendor_handler = piuio_vendor_handle_req,
    },
    .num_endpoints = 0,
    .endpoint = NULL,
};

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
    if (event->evt_id != ESB_EVENT_RX_RECEIVED) {
        return;
    }

    while (esb_read_rx_payload(&rx_payload) == 0) {
        if (rx_payload.length == sizeof(struct pad_packet)) {
            struct pad_packet pkt;
            memcpy(&pkt, rx_payload.data, sizeof(pkt));
            current_mask = pkt.mask;
            last_seq = pkt.seq;
            rx_count++;
            last_rx_ms = k_uptime_get();
        }
    }

    if (ack_dirty) {
        ack_dirty = false;
        queue_lamp_ack();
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

    err = esb_set_prefixes(addr_prefix, 8);
    if (err) {
        return err;
    }

    queue_lamp_ack();
    return esb_start_rx();
}

int main(void)
{
    gpio_devs[0] = DEVICE_DT_GET(DT_NODELABEL(gpio0));
    gpio_devs[1] = DEVICE_DT_GET(DT_NODELABEL(gpio1));

    if (device_is_ready(gpio_devs[0]) && device_is_ready(gpio_devs[1])) {
        for (size_t i = 0; i < ARRAY_SIZE(CAB_IN_PINS); i++) {
            gpio_pin_configure(gpio_devs[CAB_IN_PINS[i].port], CAB_IN_PINS[i].pin,
                               GPIO_INPUT | GPIO_PULL_UP);
        }

        for (size_t i = 0; i < ARRAY_SIZE(CAB_OUT_PINS); i++) {
            gpio_pin_configure(gpio_devs[CAB_OUT_PINS[i].port], CAB_OUT_PINS[i].pin,
                               GPIO_OUTPUT_INACTIVE);
        }
        /* LED de estado en Pro Micro nRF52840 (P0.15) */
        gpio_pin_configure(gpio_devs[0], 15, GPIO_OUTPUT_ACTIVE);
    }

    /* Habilitar USB primero para garantizar enumeracion 0547:1002 */
    int usb_err = usb_enable(NULL);
    int clk_err = clocks_start();
    int esb_err = (clk_err == 0) ? esb_init_rx() : clk_err;
    diag_clk_err = (int8_t)clk_err;
    diag_esb_err = (int8_t)esb_err;
    (void)usb_err;

    int64_t last_blink = 0;
    int led_state = 1;

    while (1) {
        get_effective_mask();
        if (ack_dirty && esb_err == 0) {
            ack_dirty = false;
            queue_lamp_ack();
        }
        if (cab_lamps_dirty) {
            cab_lamps_dirty = false;
            update_rx_ws2812();
        }
        int64_t now = k_uptime_get();
        if ((now - last_blink) >= 500) {
            last_blink = now;
            led_state ^= 1;
            if (device_is_ready(gpio_devs[0])) {
                gpio_pin_set_raw(gpio_devs[0], 15, led_state);
            }
        }
        k_sleep(K_MSEC(5));
    }

    return 0;
}

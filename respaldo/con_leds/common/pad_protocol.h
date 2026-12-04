#ifndef PAD_PROTOCOL_H_
#define PAD_PROTOCOL_H_

#include <stdint.h>
#include <stddef.h>

// Canal RF 2480 MHz (por encima de los canales Wi-Fi 1/6/11 para menos interferencias)
#define PAD_ESB_RF_CHANNEL      80
#define PAD_HEARTBEAT_MS        20
#define PAD_FAILSAFE_TIMEOUT_MS 500
#define PAD_DEBOUNCE_US         500

struct __attribute__((packed)) pad_packet {
    uint16_t mask; // Bit i = 1 cuando la entrada i está pulsada (LOW)
    uint16_t seq;
};

struct __attribute__((packed)) pad_ack_packet {
    uint8_t p1_lamps;  // piuio_out_buf[0]: bits 2..6 = LU, RU, CN, LD, RD
    uint8_t p2_lamps;  // piuio_out_buf[2]: bits 2..6 = LU, RU, CN, LD, RD
    uint8_t cab_lamps; // piuio_out_buf[1]: bit 2 = Bass Neon
};

struct pad_pin_def {
    uint8_t port; // 0 = gpio0, 1 = gpio1
    uint8_t pin;
    const char *label;
};

// 10 pines de entrada en el Pad (1P + 2P) libres de conflictos en Pro Micro nRF52840
static const struct pad_pin_def PAD_PINS[] = {
    {0, 17, "1P UL (D2)"},
    {0, 20, "1P UR (D3)"},
    {0, 22, "1P CN (D4)"},
    {0, 24, "1P DL (D5)"},
    {1,  0, "1P DR (D6)"},
    {0, 11, "2P UL (D7)"},
    {1,  4, "2P UR (D8)"},
    {1,  6, "2P CN (D9)"},
    {0, 29, "2P DL (A2/20)"},
    {0, 31, "2P DR (A3/21)"},
};

#define PAD_NUM_PINS (sizeof(PAD_PINS) / sizeof(PAD_PINS[0]))

// Botones de cabina opcionales en el emisor (bits 10 y 11 de pad_packet.mask)
#define PAD_CAB_BIT_SERVICE 10
#define PAD_CAB_BIT_TEST    11

static const struct pad_pin_def PAD_CAB_PINS[] = {
    {0,  9, "Service (D10)"},
    {0, 10, "Test (D16)"},
};

#define PAD_NUM_CAB_PINS (sizeof(PAD_CAB_PINS) / sizeof(PAD_CAB_PINS[0]))

// Tira WS2812B en emisor (TX/1 = P0.06): 1 LED x 10 flechas + 6 LEDs Neon = 16 LEDs
#define WS2812_LEDS_PER_ARROW 1
#define WS2812_LEDS_BASS      6
#define WS2812_TOTAL_LEDS     ((10 * WS2812_LEDS_PER_ARROW) + WS2812_LEDS_BASS)

// Tira WS2812B en receptor USB (TX/1 = P0.06): 12 LEDs Neon/Bass (4 grupos x 3 LEDs)
#define RX_WS2812_LEDS_PER_GROUP 3
#define RX_WS2812_NUM_GROUPS     4
#define RX_WS2812_TOTAL_LEDS     (RX_WS2812_NUM_GROUPS * RX_WS2812_LEDS_PER_GROUP)

#endif /* PAD_PROTOCOL_H_ */

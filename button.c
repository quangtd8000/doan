/*
 * button.c - Xử lý nút nhấn với debounce phần mềm
 *
 * Phương pháp: Polling + edge detection.
 * Lưu trạng thái trước đó, chỉ trả về "pressed" khi phát hiện
 * chuyển từ HIGH → LOW (falling edge trên pin) + chờ debounce.
 */

#include "config.h"
#include "button.h"
#include <avr/io.h>
#include <util/delay.h>

/* Lưu trạng thái nút lần đọc trước */
static uint8_t mode_last  = 1;  /* Pull-up → mặc định HIGH */
static uint8_t start_last = 1;

void button_init(void)
{
    /* MODE (PB3): Input + Pull-up */
    BTN_MODE_DDR  &= ~(1 << BTN_MODE_PIN);
    BTN_MODE_PORT |=  (1 << BTN_MODE_PIN);

    /* START (PB4): Input + Pull-up */
    BTN_START_DDR  &= ~(1 << BTN_START_PIN);
    BTN_START_PORT |=  (1 << BTN_START_PIN);
}

uint8_t button_mode_pressed(void)
{
    uint8_t current = (BTN_MODE_PINR >> BTN_MODE_PIN) & 0x01;

    if (mode_last == 1 && current == 0) {
        /* Phát hiện cạnh xuống → có thể là nhấn */
        _delay_ms(DEBOUNCE_DELAY_MS);

        /* Đọc lại sau debounce */
        current = (BTN_MODE_PINR >> BTN_MODE_PIN) & 0x01;
        if (current == 0) {
            mode_last = 0;
            return 1;  /* Xác nhận nhấn */
        }
    }

    mode_last = current;
    return 0;
}

uint8_t button_start_pressed(void)
{
    uint8_t current = (BTN_START_PINR >> BTN_START_PIN) & 0x01;

    if (start_last == 1 && current == 0) {
        _delay_ms(DEBOUNCE_DELAY_MS);

        current = (BTN_START_PINR >> BTN_START_PIN) & 0x01;
        if (current == 0) {
            start_last = 0;
            return 1;
        }
    }

    start_last = current;
    return 0;
}

/*
 * lcd.c - Driver LCD 16x2 chế độ 4-bit
 *
 * Giao tiếp 4-bit: gửi nibble cao trước, nibble thấp sau.
 * Tất cả pin đều trên PORTD (cấu hình qua config.h).
 */

#include "config.h"
#include "lcd.h"
#include <avr/io.h>
#include <util/delay.h>

/* ================== Hàm nội bộ ================== */

/* Tạo xung Enable (tối thiểu 450 ns, dùng 1 µs cho an toàn) */
static void lcd_pulse_en(void)
{
    LCD_EN_PORT |=  (1 << LCD_EN_PIN);
    _delay_us(1);
    LCD_EN_PORT &= ~(1 << LCD_EN_PIN);
    _delay_us(50);  /* Chờ LCD xử lý */
}

/* Gửi 4 bit (nibble) qua D4..D7 */
static void lcd_send_nibble(uint8_t nibble)
{
    /* Xóa 4 chân data */
    LCD_D4_PORT &= ~(1 << LCD_D4_PIN);
    LCD_D5_PORT &= ~(1 << LCD_D5_PIN);
    LCD_D6_PORT &= ~(1 << LCD_D6_PIN);
    LCD_D7_PORT &= ~(1 << LCD_D7_PIN);

    /* Đặt từng bit: nibble bit 0 -> D4, bit 1 -> D5, bit 2 -> D6, bit 3 -> D7 */
    if (nibble & 0x01) LCD_D4_PORT |= (1 << LCD_D4_PIN);
    if (nibble & 0x02) LCD_D5_PORT |= (1 << LCD_D5_PIN);
    if (nibble & 0x04) LCD_D6_PORT |= (1 << LCD_D6_PIN);
    if (nibble & 0x08) LCD_D7_PORT |= (1 << LCD_D7_PIN);

    lcd_pulse_en();
}

/* Gửi 1 byte (8 bit) theo chế độ 4-bit: high nibble trước */
static void lcd_send_byte(uint8_t data, uint8_t rs)
{
    if (rs)
        LCD_RS_PORT |=  (1 << LCD_RS_PIN);  /* RS=1: Data */
    else
        LCD_RS_PORT &= ~(1 << LCD_RS_PIN);  /* RS=0: Command */

    lcd_send_nibble(data >> 4);   /* High nibble */
    lcd_send_nibble(data & 0x0F); /* Low nibble */
}

/* ================== API công khai ================== */

void lcd_command(uint8_t cmd)
{
    lcd_send_byte(cmd, 0);
    if (cmd == 0x01 || cmd == 0x02)
        _delay_ms(2);  /* Clear / Home cần thêm thời gian */
}

void lcd_data(uint8_t data)
{
    lcd_send_byte(data, 1);
}

void lcd_clear(void)
{
    lcd_command(0x01);
}

void lcd_set_cursor(uint8_t row, uint8_t col)
{
    uint8_t addr = (row == 0) ? 0x00 : 0x40;
    addr += col;
    lcd_command(0x80 | addr);
}

void lcd_print(const char *str)
{
    while (*str) {
        lcd_data((uint8_t)*str++);
    }
}

void lcd_print_uint32(uint32_t val)
{
    char buf[11];  /* Max 10 chữ số + '\0' */
    char *p = buf + sizeof(buf) - 1;
    *p = '\0';

    if (val == 0) {
        *--p = '0';
    } else {
        while (val > 0) {
            *--p = '0' + (val % 10);
            val /= 10;
        }
    }
    lcd_print(p);
}

void lcd_print_float(double val, uint8_t decimals)
{
    if (val < 0) {
        lcd_data('-');
        val = -val;
    }

    /* Phần nguyên */
    uint32_t int_part = (uint32_t)val;
    lcd_print_uint32(int_part);

    if (decimals == 0) return;

    lcd_data('.');

    /* Phần thập phân */
    double frac = val - (double)int_part;
    for (uint8_t i = 0; i < decimals; i++) {
        frac *= 10.0;
        uint8_t digit = (uint8_t)frac;
        lcd_data('0' + digit);
        frac -= digit;
    }
}

void lcd_init(void)
{
    /* Cấu hình chân output cho LCD */
    LCD_RS_DDR |= (1 << LCD_RS_PIN);
    LCD_EN_DDR |= (1 << LCD_EN_PIN);
    LCD_D4_DDR |= (1 << LCD_D4_PIN);
    LCD_D5_DDR |= (1 << LCD_D5_PIN);
    LCD_D6_DDR |= (1 << LCD_D6_PIN);
    LCD_D7_DDR |= (1 << LCD_D7_PIN);

    /* Quy trình khởi tạo theo datasheet HD44780 */
    _delay_ms(50);  /* Chờ LCD power-on (>40 ms) */

    LCD_RS_PORT &= ~(1 << LCD_RS_PIN);  /* RS=0: Command */

    /* Gửi 0x03 ba lần để đảm bảo ở chế độ 8-bit trước khi chuyển 4-bit */
    lcd_send_nibble(0x03);
    _delay_ms(5);
    lcd_send_nibble(0x03);
    _delay_us(150);
    lcd_send_nibble(0x03);
    _delay_us(150);

    /* Chuyển sang chế độ 4-bit */
    lcd_send_nibble(0x02);
    _delay_us(150);

    /* Function Set: 4-bit, 2 dòng, font 5x8 */
    lcd_command(0x28);

    /* Display ON, Cursor OFF, Blink OFF */
    lcd_command(0x0C);

    /* Entry Mode: tăng con trỏ, không dịch màn hình */
    lcd_command(0x06);

    /* Xóa màn hình */
    lcd_clear();
}

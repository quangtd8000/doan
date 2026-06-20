/*
 * main.c - Đo con lắc vật lý bằng ATmega328P
 *
 * Chương trình bare-metal (không dùng Arduino), sử dụng:
 *   - Timer1 Input Capture để đo thời gian chính xác
 *   - LCD 16x2 (4-bit) để hiển thị kết quả
 *   - 2 nút nhấn: MODE (chuyển chế độ) và START (bắt đầu đo)
 *
 * Chế độ 1: Đo chu kỳ T (phương pháp 3 cạnh xuống)
 * Chế độ 2: Đo pulse / thời gian chắn sáng
 *
 * F_CPU = 16 MHz, Prescaler = 8 → 1 tick = 0.5 µs
 */

#include "button.h"
#include "config.h"
#include "lcd.h"
#include "timer1.h"

#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/delay.h>

/* ====== Biến chế độ hiện tại ====== */
static measure_mode_t current_mode = MODE_PERIOD;
static uint8_t measuring = 0; /* 1 = đang đo liên tục */

/* ====== Hiển thị chế độ trên LCD ====== */
static void display_mode(void) {
  lcd_clear();
  lcd_set_cursor(0, 0);

  if (current_mode == MODE_PERIOD) {
    lcd_print("Mode 1: Period");
    lcd_set_cursor(1, 0);
    lcd_print("Press START");
  } else {
    lcd_print("Mode 2: Pulse");
    lcd_set_cursor(1, 0);
    lcd_print("Press START");
  }
}

/* ====== Hiển thị kết quả đo chu kỳ T ====== */
static void display_period_result(uint32_t t1, uint32_t t2) {
  uint32_t delta_ticks = t2 - t1;

  /* T (giây) = delta_ticks * TICK_US / 1e6 */
  double t_seconds = (double)delta_ticks * TICK_US / 1000000.0;

  /* T (ms) = delta_ticks * TICK_US / 1000 */
  double t_ms = (double)delta_ticks * TICK_US / 1000.0;

  lcd_clear();
  lcd_set_cursor(0, 0);
  lcd_print("T=");
  lcd_print_float(t_seconds, 4);
  lcd_print(" s");

  lcd_set_cursor(1, 0);
  lcd_print_float(t_ms, 2);
  lcd_print(" ms");
}

/* ====== Hiển thị kết quả đo pulse ====== */
static void display_pulse_result(uint32_t t_start, uint32_t t_stop) {
  uint32_t delta_ticks = t_stop - t_start;

  /* Thời gian chắn (µs) = delta_ticks * TICK_US */
  double pulse_us = (double)delta_ticks * TICK_US;

  /* Thời gian chắn (ms) */
  double pulse_ms = pulse_us / 1000.0;

  lcd_clear();
  lcd_set_cursor(0, 0);

  if (pulse_ms >= 1.0) {
    /* Hiển thị ms nếu ≥ 1 ms */
    lcd_print("Dt=");
    lcd_print_float(pulse_ms, 3);
    lcd_print(" ms");
  } else {
    /* Hiển thị µs nếu < 1 ms */
    lcd_print("Dt=");
    lcd_print_float(pulse_us, 1);
    lcd_print(" us");
  }

  lcd_set_cursor(1, 0);
  lcd_print_uint32(delta_ticks);
  lcd_print(" ticks");
}

/* ====== MAIN ====== */
int main(void) {
  /* Khởi tạo phần cứng */
  lcd_init();
  button_init();
  timer1_init();

  /* Bật ngắt toàn cục */
  sei();

  /* Hiển thị chế độ ban đầu */
  display_mode();

  /* ---- Vòng lặp chính ---- */
  while (1) {

    /* === Xử lý nút MODE === */
    if (button_mode_pressed()) {
      /* Dừng đo liên tục nếu đang chạy */
      measuring = 0;
      timer1_stop_capture();

      /* Luân phiên chế độ */
      if (current_mode == MODE_PERIOD)
        current_mode = MODE_PULSE;
      else
        current_mode = MODE_PERIOD;

      g_state = STATE_IDLE;
      display_mode();
    }

    /* === Xử lý nút START === */
    if (button_start_pressed()) {
      measuring = 1; /* Bật đo liên tục */
      if (current_mode == MODE_PERIOD) {
        lcd_clear();
        lcd_set_cursor(0, 0);
        lcd_print("Measuring T...");
        lcd_set_cursor(1, 0);
        lcd_print("Continuous");
        timer1_start_period();

      } else {
        lcd_clear();
        lcd_set_cursor(0, 0);
        lcd_print("Measuring Pulse");
        lcd_set_cursor(1, 0);
        lcd_print("Continuous");
        timer1_start_pulse();
      }
    }

    /* === Kiểm tra kết quả đo === */
    if (g_data_ready) {
      /* Đọc kết quả (tắt ngắt tạm để đảm bảo atomic) */
      cli();
      uint32_t t1 = g_t1;
      uint32_t t2 = g_t2;
      g_data_ready = 0;
      measure_state_t done_state = g_state;
      g_state = STATE_IDLE;
      sei();

      if (done_state == STATE_T_DONE) {
        display_period_result(t1, t2);
      } else if (done_state == STATE_P_DONE) {
        display_pulse_result(t1, t2);
      }

      /* Đo liên tục: tự động restart sau khi hiển thị */
      if (measuring) {
        _delay_ms(300); /* Hiển thị kết quả 300ms cho dễ đọc */
        if (current_mode == MODE_PERIOD)
          timer1_start_period();
        else
          timer1_start_pulse();
      }
    }

    _delay_ms(10); /* Giảm tần suất polling, tiết kiệm CPU */
  }

  return 0;
}

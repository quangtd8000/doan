/*
 * timer1.c - Timer1 Input Capture cho đo con lắc vật lý
 *
 * ========== GIẢI THÍCH CẤU HÌNH TIMER1 ==========
 *
 * TCCR1A = 0:
 *   - Normal mode (WGM1[3:0] = 0000), timer đếm từ 0 đến 0xFFFF rồi tràn.
 *   - Không sử dụng Output Compare (OC1A/OC1B).
 *
 * TCCR1B:
 *   - ICNC1 (bit 7): Input Capture Noise Canceler = 1
 *       → Lấy mẫu 4 lần liên tiếp trước khi xác nhận cạnh, lọc nhiễu phần cứng.
 *   - ICES1 (bit 6): Input Capture Edge Select
 *       → 0 = Falling Edge, 1 = Rising Edge.
 *       → Thay đổi động trong ISR khi đo pulse.
 *   - CS11 (bit 1): Clock Select = prescaler /8
 *       → 16 MHz / 8 = 2 MHz → 1 tick = 0.5 µs.
 *
 * TIMSK1:
 *   - ICIE1 (bit 5): Input Capture Interrupt Enable
 *       → Bật khi bắt đầu đo, tắt khi đo xong.
 *   - TOIE1 (bit 0): Timer Overflow Interrupt Enable
 *       → LUÔN BẬT để đếm số lần tràn (ovf_count).
 *       → Mỗi overflow = 65536 ticks = 32.768 ms.
 *       → Thời gian tuyệt đối = ovf_count * 65536 + ICR1.
 *
 * XỬ LÝ RACE CONDITION GIỮA OVF VÀ ICR:
 *   Khi đọc ICR1 trong ISR CAPT, có thể overflow vừa xảy ra nhưng
 *   OVF ISR chưa kịp chạy (vì CAPT có cùng priority). Kiểm tra:
 *   - Nếu cờ TOV1 đang set VÀ ICR1 < 0x8000 (giá trị nhỏ = đã wrap),
 *     thì cộng thêm 1 vào ovf_count cục bộ.
 */

#include "config.h"
#include "timer1.h"
#include <avr/io.h>
#include <avr/interrupt.h>

/* ====== Biến toàn cục ====== */
volatile measure_state_t g_state      = STATE_IDLE;
volatile uint32_t        g_t1         = 0;
volatile uint32_t        g_t2         = 0;
volatile uint8_t         g_data_ready = 0;

/* Đếm số lần Timer1 tràn (overflow) */
static volatile uint32_t ovf_count = 0;

/* ====== Hàm tiện ích nội bộ ====== */

/* Đọc thời gian tuyệt đối (32-bit ticks) từ ICR1 + ovf_count,
 * có xử lý race condition. Gọi trong ISR CAPT. */
static inline uint32_t capture_timestamp(void)
{
    uint16_t icr = ICR1;          /* Đọc giá trị bắt được (phần cứng latch) */
    uint32_t ovf = ovf_count;     /* Copy ovf_count */

    /* Race fix: overflow xảy ra nhưng OVF ISR chưa chạy */
    if ((TIFR1 & (1 << TOV1)) && (icr < 0x8000))
        ovf++;

    return ovf * 65536UL + icr;
}

/* Đặt cạnh bắt: falling (0) hoặc rising (1) */
static inline void set_capture_edge(uint8_t rising)
{
    if (rising)
        TCCR1B |=  (1 << ICES1);  /* Rising edge */
    else
        TCCR1B &= ~(1 << ICES1);  /* Falling edge */

    /* Xóa cờ ICF1 để tránh ngắt giả sau khi đổi cạnh */
    TIFR1 |= (1 << ICF1);
}

/* ====== ISR Timer1 Overflow ====== */
ISR(TIMER1_OVF_vect)
{
    ovf_count++;
}

/* ====== ISR Timer1 Input Capture ====== */
ISR(TIMER1_CAPT_vect)
{
    uint32_t t = capture_timestamp();

    switch (g_state) {

    /* ---- Chế độ 1: Đo chu kỳ T (3 cạnh xuống) ---- */
    case STATE_T_WAIT_FALL1:
        g_t1 = t;
        g_state = STATE_T_WAIT_FALL2;
        break;

    case STATE_T_WAIT_FALL2:
        /* Bỏ qua cạnh xuống thứ 2 (mới nửa chu kỳ) */
        g_state = STATE_T_WAIT_FALL3;
        break;

    case STATE_T_WAIT_FALL3:
        g_t2 = t;
        g_state = STATE_T_DONE;
        g_data_ready = 1;
        /* Tắt ngắt Input Capture, giữ OVF */
        TIMSK1 &= ~(1 << ICIE1);
        break;

    /* ---- Chế độ 2: Đo pulse (cạnh lên → cạnh xuống) ---- */
    case STATE_P_WAIT_RISE:
        g_t1 = t;
        g_state = STATE_P_WAIT_FALL;
        /* Chuyển sang bắt cạnh xuống */
        set_capture_edge(0);
        break;

    case STATE_P_WAIT_FALL:
        g_t2 = t;
        g_state = STATE_P_DONE;
        g_data_ready = 1;
        /* Tắt ngắt Input Capture */
        TIMSK1 &= ~(1 << ICIE1);
        break;

    default:
        /* Trạng thái không mong đợi → tắt capture */
        TIMSK1 &= ~(1 << ICIE1);
        break;
    }
}

/* ====== API ====== */

void timer1_init(void)
{
    /* ICP1 (PB0) = Input, bật pull-up */
    ICP1_DDR  &= ~(1 << ICP1_PIN);
    ICP1_PORT |=  (1 << ICP1_PIN);

    TCCR1A = 0;  /* Normal mode */

    /* Noise Canceler ON, Falling edge mặc định, Prescaler /8 */
    TCCR1B = (1 << ICNC1) | (1 << CS11);

    /* Reset counter */
    TCNT1 = 0;
    ovf_count = 0;

    /* Chỉ bật OVF interrupt, chưa bật Capture (chờ START) */
    TIMSK1 = (1 << TOIE1);
}

void timer1_start_period(void)
{
    cli();

    /* Reset state */
    g_state = STATE_T_WAIT_FALL1;
    g_data_ready = 0;
    g_t1 = 0;
    g_t2 = 0;

    /* Reset timer để timestamp bắt đầu từ 0 */
    TCNT1 = 0;
    ovf_count = 0;
    TIFR1 |= (1 << TOV1);  /* Xóa cờ tràn cũ */

    /* Cấu hình bắt Falling Edge (thanh đi ra → mức sáng) */
    set_capture_edge(0);

    /* Bật ngắt Input Capture */
    TIMSK1 |= (1 << ICIE1);

    sei();
}

void timer1_start_pulse(void)
{
    cli();

    /* Reset state */
    g_state = STATE_P_WAIT_RISE;
    g_data_ready = 0;
    g_t1 = 0;
    g_t2 = 0;

    /* Reset timer để timestamp bắt đầu từ 0 */
    TCNT1 = 0;
    ovf_count = 0;
    TIFR1 |= (1 << TOV1);

    /* Cấu hình bắt Rising Edge (thanh đi vào → che sáng) */
    set_capture_edge(1);

    /* Bật ngắt Input Capture */
    TIMSK1 |= (1 << ICIE1);

    sei();
}

void timer1_stop_capture(void)
{
    /* Tắt ngắt Input Capture, giữ OVF */
    TIMSK1 &= ~(1 << ICIE1);
    g_state = STATE_IDLE;
}

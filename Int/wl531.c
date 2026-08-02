/**
 * @file    Wl531.c
 * @brief   WL531 无线解码模块 - Timer0轮询版，双帧确认
 */

#include "Wl531.h"

static Wl531_State g_state;
static u16         g_last_tick;
static u16         g_tick;
static u32         g_buf;
static u32         g_last_code;
static u8          g_bit_count;
static u8          g_done;
static u8          g_prev_level;
static u8          g_first_edge;

static u16 Wl531_TickDelta(u16 now, u16 last)
{
    return now - last;
}

void Wl531_Init(void)
{
    GPIO_InitTypeDef gpio;
    TIM_InitTypeDef tim;

    gpio.Mode = GPIO_HighZ;
    gpio.Pin  = WL531_LEVEL_PIN;
    GPIO_Inilize(WL531_LEVEL_PORT, &gpio);

    tim.TIM_Mode      = TIM_16BitAutoReload;
    tim.TIM_ClkSource = TIM_CLOCK_1T;
    tim.TIM_ClkOut    = DISABLE;
    tim.TIM_Value     = 65536 - 1200;
    tim.TIM_PS        = 0;
    tim.TIM_Run       = ENABLE;
    Timer_Inilize(Timer0, &tim);
    NVIC_Timer0_Init(ENABLE, Priority_1);

    g_state      = WL531_STATE_IDLE;
    g_last_tick  = 0;
    g_tick       = 0;
    g_buf        = 0;
    g_last_code  = 0;
    g_bit_count  = 0;
    g_done       = 0;
    g_prev_level = 1;
    g_first_edge = 0;
}

void Wl531_Poll_50us(void)
{
    u8  level;
    u16 width;

    g_tick++;
    level = (P3 & WL531_LEVEL_PIN) ? 1 : 0;

    if (level != g_prev_level) {
        g_prev_level = level;

        if (!g_first_edge) {
            g_first_edge = 1;
            g_last_tick  = g_tick;
            return;
        }

        width = Wl531_TickDelta(g_tick, g_last_tick);
        g_last_tick = g_tick;

        switch (g_state) {

        case WL531_STATE_IDLE:
            if (level == 1 &&
                width >= (WL531_SYNC_MIN_US / 50) &&
                width <= (WL531_SYNC_MAX_US / 50)) {
                g_state     = WL531_STATE_SYNC;
                g_buf       = 0;
                g_bit_count = 0;
            }
            break;

        case WL531_STATE_SYNC:
        case WL531_STATE_DATA:
            if (level == 0) {
                if (width >= (WL531_BIT_THRESH_US / 50))
                    g_buf |= ((u32)1 << g_bit_count);
                g_bit_count++;
                if (g_bit_count >= WL531_CODE_BITS) {
                    g_state = WL531_STATE_DONE;
                    g_done  = 1;
                }
            }
            break;

        case WL531_STATE_DONE:
            break;

        default:
            g_state = WL531_STATE_IDLE;
            break;
        }
    }

    if (g_state != WL531_STATE_IDLE) {
        if (Wl531_TickDelta(g_tick, g_last_tick) >= (WL531_TIMEOUT_US / 50)) {
            g_state     = WL531_STATE_IDLE;
            g_bit_count = 0;
            g_buf       = 0;
        }
    }
}


Wl531_Result Wl531_GetCode(void)
{
    Wl531_Result result;
    u16 id;
    u8  key;

    if (g_done) {
        /* 双帧确认 */
        if (g_buf != 0 && g_buf == g_last_code) {

            id  = (u16)(g_buf & 0xFFFF);            /* 低 16 位 = ID */
            key = (u8)((g_buf >> 16) & 0xFF);       /* 高 8 位 = 按键 */

            /* 校验1：ID 必须匹配 */
            if (id == 0x0003) {

                /* 校验2：按键必须正好 2 个 bit（一对手拉手） */
                if (key == 0xC0 || key == 0x30 ||
                    key == 0x0C || key == 0x03) {

                    result.value = g_buf;
                    result.valid = 1;
                } else {
                    result.value = 0;
                    result.valid = 0;
                }
            } else {
                result.value = 0;
                result.valid = 0;
            }
        } else {
            result.value = 0;
            result.valid = 0;
        }
        g_last_code = g_buf;
        g_done  = 0;
        g_state = WL531_STATE_IDLE;
    } else {
        result.value = 0;
        result.valid = 0;
    }
    return result;
}
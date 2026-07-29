/**
 * @file    Wl531.c
 * @brief   WL531 无线解码模块 - 实现
 */

#include "Wl531.h"

/* ---- 内部状态 ---- */
static Wl531_State g_state;
static u16         g_last_tick;
static u16         g_tick;
static u32         g_buf;
static u8          g_bit_count;
static u8          g_done;

/* ---- 内部辅助 ---- */

/** @brief 获取当前软件计数器值（每单位 50us） */
static u16 Wl531_GetTick(void)
{
    return g_tick;
}

/** @brief 计算两次计数差值（处理 16 位回绕） */
static u16 Wl531_TickDelta(u16 now, u16 last)
{
    return now - last;
}

/* ---- 初始化 ---- */

/** @brief 初始化 WL531 无线解码模块 */
void Wl531_Init(void)
{
    GPIO_InitTypeDef gpio;
    EXTI_InitTypeDef exti;

    gpio.Mode = GPIO_HighZ;
    gpio.Pin  = WL531_INT_PIN;
    GPIO_Inilize(WL531_INT_PORT, &gpio);

    gpio.Mode = GPIO_HighZ;
    gpio.Pin  = WL531_LEVEL_PIN;
    GPIO_Inilize(WL531_LEVEL_PORT, &gpio);

    exti.EXTI_Mode = EXT_MODE_RiseFall;
    Ext_Inilize(EXT_INT0, &exti);

    NVIC_INT0_Init(ENABLE, Priority_1);

    g_state     = WL531_STATE_IDLE;
    g_last_tick = 0;
    g_tick      = 0;
    g_buf       = 0;
    g_bit_count = 0;
    g_done      = 0;
}

/* ---- INT0 中断服务 ---- */

/** @brief INT0 中断服务函数（中断向量 0） */
void Wl531_Isr_Handler(void) interrupt INT0_VECTOR
{
    u16 now;
    u16 width;
    u8  level;

    now   = Wl531_GetTick();
    level = (P3 & WL531_LEVEL_PIN) ? 1 : 0;

    width = Wl531_TickDelta(now, g_last_tick);
    g_last_tick = now;

    switch (g_state) {

    case WL531_STATE_IDLE:
        if (level == 0) {
            if (width >= (WL531_SYNC_MIN_US / 50) &&
                width <= (WL531_SYNC_MAX_US / 50)) {
                g_state     = WL531_STATE_SYNC;
                g_buf       = 0;
                g_bit_count = 0;
            }
        }
        break;

    case WL531_STATE_SYNC:
        if (level == 0) {
            if (width < (WL531_BIT_THRESH_US / 50)) {
                g_buf |= ((u32)0 << g_bit_count);
            } else {
                g_buf |= ((u32)1 << g_bit_count);
            }
            g_bit_count++;
            if (g_bit_count >= WL531_CODE_BITS) {
                g_state = WL531_STATE_DONE;
                g_done  = 1;
            } else {
                g_state = WL531_STATE_DATA;
            }
        }
        break;

    case WL531_STATE_DATA:
        if (level == 0) {
            if (width < (WL531_BIT_THRESH_US / 50)) {
                g_buf |= ((u32)0 << g_bit_count);
            } else {
                g_buf |= ((u32)1 << g_bit_count);
            }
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

/* ---- 定时器回调 ---- */

/** @brief 每 50us 由系统定时器 ISR 调用 */
void Wl531_Timer_50us(void)
{
    u16 tick;

    g_tick++;

    if (g_state != WL531_STATE_IDLE) {
        tick = Wl531_TickDelta(g_tick, g_last_tick);
        if (tick >= (WL531_TIMEOUT_US / 50)) {
            g_state     = WL531_STATE_IDLE;
            g_bit_count = 0;
            g_buf       = 0;
        }
    }
}

/* ---- 公开接口 ---- */

/** @brief 取走解码结果，取后清零 */
Wl531_Result Wl531_GetCode(void)
{
    Wl531_Result result;

    if (g_done) {
        result.value = g_buf;
        result.valid = 1;
        g_done       = 0;
        g_state      = WL531_STATE_IDLE;
    } else {
        result.value = 0;
        result.valid = 0;
    }

    return result;
}
/**
 * @file    key.c
 * @brief   四按键驱动 - 实现
 *          四个按键低电平有效，松开触发短按。
 *          长按和双键组合到达阈值立即触发，不等待松开。
 *          按住不重复触发。双键中途松开不产生任何事件。
 */

#include "key.h"

/* ═══════ 单键内部状态 ═══════ */
typedef struct {
    u8   pin;           /**< 引脚掩码                       */
    u8   debounce;      /**< 消抖计数                       */
    u8   stable;        /**< 当前稳定状态: 1=按下            */
    u8   last;          /**< 上次稳定状态                    */
    u8   suppress;      /**< 抑制下次短按（双键中途松开用）    */
    u8   long_done;     /**< 长按已触发，避免重复            */
    u16  tick;          /**< 按下持续 tick 数               */
} KeySlot;

static KeySlot g_key[4];
static u8      g_event;
static u16     g_dual_up_stop;
static u16     g_dual_dn_stop;
static u8      g_dual_up_done;   /* 上+停已触发 */
static u8      g_dual_dn_done;   /* 下+停已触发 */
/**
 * @brief 按键初始化
 */
void Key_Init(void)
{
    u8 i;
    GPIO_InitTypeDef gpio;

    /* GPIO 初始化 - STM32 风格 */
    gpio.Mode = GPIO_HighZ;
    gpio.Pin  = KEY_ALL_MASK;
    GPIO_Inilize(GPIO_P2, &gpio);

    /* 内部上拉（按键接地，空闲时高电平） */
    P2_PULL_UP_ENABLE(KEY_ALL_MASK);

    g_event = KEY_NONE;
    g_dual_up_stop = 0;
    g_dual_dn_stop = 0;
    g_dual_up_done = 0;
    g_dual_dn_done = 0;

    g_key[0].pin = KEY_UP_PIN;
    g_key[1].pin = KEY_DOWN_PIN;
    g_key[2].pin = KEY_STOP_PIN;
    g_key[3].pin = KEY_LOCK_PIN;

    for (i = 0; i < 4; i++) {
        g_key[i].debounce   = 0;
        g_key[i].stable     = 0;
        g_key[i].last       = 0;
        g_key[i].suppress   = 0;
        g_key[i].long_done  = 0;
        g_key[i].tick       = 0;
    }
}

/**
 * @brief 每 10ms 由定时器 ISR 调用一次
 */
void Key_Scan_10ms(void)
{
    u8 i;
    u8 raw = KEY_PORT & KEY_ALL_MASK;
    //u8 raw = P2 & KEY_ALL_MASK;
    u8 up_pressed, dn_pressed, st_pressed;

    /* ── 逐键消抖 ── */
    for (i = 0; i < 4; i++) {
        if (raw & g_key[i].pin) {
            g_key[i].debounce = 0;
        } else {
            if (g_key[i].debounce < 255)
                g_key[i].debounce++;
        }

         if (g_key[i].debounce >= KEY_DEBOUNCE_TICK) {
            if (!g_key[i].stable) {
                g_key[i].long_done = 0;
            }
            g_key[i].stable = 1;
            if (g_key[i].tick < 65535)
                g_key[i].tick++;
        } else {
            g_key[i].stable = 0;
            g_key[i].tick = 0;
        }
    }

    /* ── 双键组合：上 + 停止 ── */
    up_pressed  = g_key[0].stable;
    st_pressed  = g_key[2].stable;

    if (up_pressed && st_pressed && !g_dual_up_done) {
        g_dual_up_stop++;
        if (g_dual_up_stop >= KEY_DOUBLE_15S) {
            g_dual_up_stop = 0;
            //Key_ClearAll();
            g_dual_up_done = 1;
            g_key[0].suppress = 1;
            g_key[2].suppress = 1;
            g_event = KEY_UP_STOP_LONG;
            return;
        }
    } else if (!up_pressed || !st_pressed) {
        if (g_dual_up_stop > 0) {
            g_key[0].suppress = 1;
            g_key[2].suppress = 1;
        }
        g_dual_up_stop = 0;
        g_dual_up_done = 0;
    }

    /* ── 双键组合：下 + 停止 ── */
    dn_pressed = g_key[1].stable;

    if (dn_pressed && st_pressed && !g_dual_dn_done) {
        g_dual_dn_stop++;
        if (g_dual_dn_stop >= KEY_DOUBLE_15S) {
            g_dual_dn_stop = 0;
            //Key_ClearAll();
            g_dual_dn_done = 1;
            g_key[1].suppress = 1;
            g_key[2].suppress = 1;
            g_event = KEY_DN_STOP_LONG;
            return;
        }
    } else if (!dn_pressed || !st_pressed) {
        if (g_dual_dn_stop > 0) {
            g_key[1].suppress = 1;
            g_key[2].suppress = 1;
        }
        g_dual_dn_stop = 0;
        g_dual_dn_done = 0;
    }

    /* ── 锁键 30s 长按 ── */
    if (g_key[3].stable && g_key[3].tick >= KEY_LONG_30S
        && !g_key[3].long_done) {
        g_key[3].long_done = 1;
        g_event = KEY_LOCK_LONG;
    }

    /* ── 短按：下降沿（松开瞬间）+ 未被抑制 ── */
    for (i = 0; i < 4; i++) {
        if (g_key[i].last && !g_key[i].stable) {
            if (g_key[i].suppress) {
                g_key[i].suppress = 0;
            } else if (!g_key[i].long_done) {
                if (i == 0)      g_event = KEY_UP_SHORT;
                else if (i == 1) g_event = KEY_DOWN_SHORT;
                else if (i == 2) g_event = KEY_STOP_SHORT;
                else if (i == 3) g_event = KEY_LOCK_SHORT;
            }
        }
        g_key[i].last = g_key[i].stable;
    }
}

/**
 * @brief 取走一个按键事件，取后清零
 * @return 按键事件枚举值，无事件返回 KEY_NONE
 */
u8 Key_GetEvent(void)
{
    u8 ev = g_event;
    g_event = KEY_NONE;
    return ev;
}

/**
 * @brief 清空所有按键状态
 */
void Key_ClearAll(void)
{
    u8 i;
    g_event = KEY_NONE;
    g_dual_up_stop = 0;
    g_dual_dn_stop = 0;
    g_dual_up_done = 0;
    g_dual_dn_done = 0;
    for (i = 0; i < 4; i++) {
        g_key[i].debounce   = 0;
        g_key[i].stable     = 0;
        g_key[i].last       = 0;
        g_key[i].suppress   = 0;
        g_key[i].long_done  = 0;
        g_key[i].tick       = 0;
    }
}
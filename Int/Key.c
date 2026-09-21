/**
 * @file    key.c
 * @brief   四按键驱动 - 实现
 *          四个按键低电平有效，松开触发短按。
 *          长按和双键组合到达阈值立即触发，不等待松开。
 *          按住不重复触发。双键中途松开不产生任何事件。
 *          事件全部进 Com 层队列，按下一个键依次产生：
 *          PRESS(按下沿) -> SHORT(松开无长按) -> RELEASE(松开沿)
 */

#include "key.h"
#include "Queue.h"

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
static Queue_t g_key_q;            /* 按键事件队列 */
static u8      g_key_evt_buf[16];   /* 队列缓冲（16 个事件） */
static u8      g_key_lock[4];      /* 松开后禁止新按下沿的锁定 */
static u16     g_dual_up_return;
static u16     g_dual_dn_return;
static u8      g_dual_up_done;   /* 上+返回已触发 */
static u8      g_dual_dn_done;   /* 下+返回已触发 */

/**
 * @brief  Queue a physical key event from the Timer3 ISR.
 *
 * @param  ev Key event to enqueue.
 *
 * @note   This function must only be called by Key_Scan_10ms().
 * @note   It has a separate call frame from Key_PushRemote().
 */
static void Key_PushPhysical(u8 ev)
{
    u8 save_ea;
    u8 next;

    save_ea = EA;
    EA = 0;

    next = (u8)((g_key_q.write + 1) % g_key_q.size);

    if (next != g_key_q.read)
    {
        g_key_q.buf[g_key_q.write] = ev;
        g_key_q.write = next;
    }

    EA = save_ea;
}

/**
 * @brief  Queue a remote key event from the main context.
 *
 * @param  ev Key event to enqueue.
 *
 * @note   This function is called directly by Wl531_Key_Scan_10ms().
 * @note   It has a separate call frame from Key_PushPhysical().
 */
void Key_PushRemote(u8 ev)
{
    u8 save_ea;
    u8 next;

    save_ea = EA;
    EA = 0;

    next = (u8)((g_key_q.write + 1) % g_key_q.size);

    if (next != g_key_q.read)
    {
        g_key_q.buf[g_key_q.write] = ev;
        g_key_q.write = next;
    }

    EA = save_ea;
}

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

    Queue_Init(&g_key_q, g_key_evt_buf, sizeof(g_key_evt_buf));
    for (i = 0; i < 4; i++)
        g_key_lock[i] = 0;
    g_dual_up_return = 0;
    g_dual_dn_return = 0;
    g_dual_up_done = 0;
    g_dual_dn_done = 0;

    g_key[0].pin = KEY_UP_PIN;
    g_key[1].pin = KEY_DOWN_PIN;
    g_key[2].pin = KEY_RETURN_PIN;
    g_key[3].pin = KEY_CONFIRM_PIN;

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
    u8 up_pressed, dn_pressed, ret_pressed;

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

    /* ── 双键组合：上 + 返回 ── */
    /* 松开锁定递减 */
    for (i = 0; i < 4; i++)
        if (g_key_lock[i])
            g_key_lock[i]--;

    up_pressed  = g_key[0].stable;
    ret_pressed = g_key[2].stable;

    if (up_pressed && ret_pressed && !g_dual_up_done) {
        g_dual_up_return++;
        if (g_dual_up_return >= KEY_DOUBLE_15S) {
            g_dual_up_return = 0;
            g_dual_up_done = 1;
            g_key[0].long_done = 1;
            g_key[2].long_done = 1;
            Key_PushPhysical(KEY_UP_RETURN_LONG);
            return;
        }
    } else if (!up_pressed || !ret_pressed) {
        if (g_dual_up_return > 0) {
            g_key[0].suppress = 1;
            g_key[2].suppress = 1;
        }
        g_dual_up_return = 0;
        g_dual_up_done = 0;
    }

    /* ── 双键组合：下 + 返回（同理）── */
    dn_pressed = g_key[1].stable;
    if (dn_pressed && ret_pressed && !g_dual_dn_done) {
        g_dual_dn_return++;
        if (g_dual_dn_return >= KEY_DOUBLE_15S) {
            g_dual_dn_return = 0;
            g_dual_dn_done = 1;
            g_key[1].long_done = 1;
            g_key[2].long_done = 1;
            Key_PushPhysical(KEY_DN_RETURN_LONG);
            return;
        }
    } else if (!dn_pressed || !ret_pressed) {
        if (g_dual_dn_return > 0) {
            g_key[1].suppress = 1;
            g_key[2].suppress = 1;
        }
        g_dual_dn_return = 0;
        g_dual_dn_done = 0;
    }

    /* ── 确认键长按 ── */
    if (g_key[3].stable && g_key[3].tick >= KEY_LONG_TIME
        && !g_key[3].long_done) {
        g_key[3].long_done = 1;
        Key_PushPhysical(KEY_CONFIRM_LONG);
    }

    /* ── 沿检测：按下发 PRESS，松开发 SHORT + RELEASE ── */
    for (i = 0; i < 4; i++)
    {
        if (!g_key[i].last && g_key[i].stable)          /* 按下沿 */
        {
            if (!g_key_lock[i])
            {
                if (i == 0)      Key_PushPhysical(KEY_UP_PRESS);
                else if (i == 1) Key_PushPhysical(KEY_DOWN_PRESS);
                else if (i == 2) Key_PushPhysical(KEY_RETURN_PRESS);
                else if (i == 3) Key_PushPhysical(KEY_CONFIRM_PRESS);
            }
        }
        else if (g_key[i].last && !g_key[i].stable)     /* 松开沿 */
        {
            g_key_lock[i] = KEY_RELEASE_LOCK_TICK;
            if (g_key[i].suppress)
            {
                g_key[i].suppress = 0;
            }
            else if (!g_key[i].long_done)
            {
                if (i == 0)      Key_PushPhysical(KEY_UP_SHORT);
                else if (i == 1) Key_PushPhysical(KEY_DOWN_SHORT);
                else if (i == 2) Key_PushPhysical(KEY_RETURN_SHORT);
                else if (i == 3) Key_PushPhysical(KEY_CONFIRM_SHORT);
            }
            if (i == 0)      Key_PushPhysical(KEY_UP_RELEASE);
            else if (i == 1) Key_PushPhysical(KEY_DOWN_RELEASE);
            else if (i == 2) Key_PushPhysical(KEY_RETURN_RELEASE);
            else if (i == 3) Key_PushPhysical(KEY_CONFIRM_RELEASE);
        }
        /* 上下键按住重复：350ms 后每 80ms 发一次 LONG 事件 */
        if (i < 2 && g_key[i].stable &&
            g_key[i].tick >= KEY_REPEAT_START_TICK &&
            (g_key[i].tick % KEY_REPEAT_INTERVAL) == 0)
        {
            if (i == 0)
                Key_PushPhysical(KEY_UP_LONG);
            else
                Key_PushPhysical(KEY_DOWN_LONG);
        }

        g_key[i].last = g_key[i].stable;
    }
}

/**
 * @brief 取走一个按键事件，取后自动出队
 * @return 按键事件枚举值，无事件返回 KEY_NONE
 */
u8 Key_GetEvent(void)
{
    u8 ev;

    if (!Dequeue(&g_key_q, &ev))
        return KEY_NONE;
    return ev;
}

/**
 * @brief 清空所有按键状态
 */
void Key_ClearAll(void)
{
    u8 i;
    u8 tmp;

    while (Dequeue(&g_key_q, &tmp));      /* 清空按键事件队列 */
    g_dual_up_return = 0;
    g_dual_dn_return = 0;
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

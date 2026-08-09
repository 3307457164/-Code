/**
 * @file    Wl531.c
 * @brief   WL531 无线解码模块 - Timer0轮询版
 *          解码层出"有效帧"，虚拟键层把码流聚合成和物理按键一致的
 *          KeyEvent（PRESS -> SHORT/LONG -> RELEASE），一次点按只出一组。
 *          事件通过 Key_Inject() 进按键队列，main.c 一行不用改。
 */

#include "Wl531.h"
#include "Key.h"

/* ---- 遥控按键码 -> 按键序号（0=上 1=下 2=返回 3=确认）----
 *   这 4 个值是"2 bit 手拉手"码，顺序请按你的遥控实测确认！ */
static const u8 code g_rc_key_map[4] = { 0xC0, 0x03, 0x0C, 0x30 };

/* ---- 虚拟键参数（10ms 扫描） ---- */
#define RC_RELEASE_US   200000    /* 无新帧 200ms 判松开（要大于码流组间隔） */
#define RC_KEY_CONFIRM  3         /* 确认键序号（唯一支持长按的键） */

/* ---- 各按键对应的 KeyEvent（与 Key.h 枚举值一致） ---- */
static const u8 code g_rc_press_evt[4] = {
    KEY_UP_PRESS, KEY_DOWN_PRESS, KEY_RETURN_PRESS, KEY_CONFIRM_PRESS
};
static const u8 code g_rc_short_evt[4] = {
    KEY_UP_SHORT, KEY_DOWN_SHORT, KEY_RETURN_SHORT, KEY_CONFIRM_SHORT
};
static const u8 code g_rc_release_evt[4] = {
    KEY_UP_RELEASE, KEY_DOWN_RELEASE, KEY_RETURN_RELEASE, KEY_CONFIRM_RELEASE
};

static Wl531_State volatile g_state;
static u16                  g_last_tick;
static u16 volatile         g_tick;
static u32 volatile         g_buf;
static u32                  g_last_code;
static u8                   g_bit_count;
static u8 volatile          g_done;
static u8                   g_prev_level;
static u8                   g_first_edge;
static u8 volatile          g_last_valid; /* 上一帧校验通过 */
static u16                  g_rc_frame_tick;      /* 最近有效帧的 tick（50us） */
static u8                   g_rc_pressed;          /* 虚拟键：有键按住 */
static u8                   g_rc_key;              /* 按住键序号 0..3 */
static u16                  g_rc_tick;            /* 按住持续 10ms tick 数 */
static u8                   g_rc_long_done;        /* 长按已触发 */

static u16 Wl531_TickDelta(u16 now, u16 last)
{
    return now - last;
}

/* ---- 帧校验：返回 0..3 按键序号，0xFF = 无效帧 ---- */
static u8 Wl531_CheckFrame(u32 buf)
{
    u16 id;
    u8  key;
    u8  i;

    id  = (u16)(buf & 0xFFFF);            /* 低 16 位 = ID */
    key = (u8)((buf >> 16) & 0xFF);       /* 高 8 位 = 按键 */

    if (id != 0x0003)                     /* ID 必须匹配 */
        return 0xFF;

    for (i = 0; i < 4; i++)               /* 按键必须在映射表内 */
    {
        if (key == g_rc_key_map[i])
            return i;
    }
    return 0xFF;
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

    g_state         = WL531_STATE_IDLE;
    g_last_tick     = 0;
    g_tick          = 0;
    g_buf           = 0;
    g_last_code     = 0;
    g_bit_count     = 0;
    g_done          = 0;
    g_prev_level    = 1;
    g_first_edge    = 0;
    g_last_valid    = 0;
    g_rc_frame_tick = 0;
    g_rc_pressed    = 0;
    g_rc_key        = 0;
    g_rc_tick       = 0;
    g_rc_long_done  = 0;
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
            g_state      = WL531_STATE_IDLE;
            g_bit_count  = 0;
            g_buf        = 0;
            g_last_valid = 0;    /* 码流中断：下一段重新双帧确认 */
        }
    }
}

Wl531_Result Wl531_GetCode(void)
{
    Wl531_Result result;
    u8 key;

    result.value = 0;
    result.valid = 0;

    if (g_done)
    {
        key = Wl531_CheckFrame(g_buf);

        /* 双帧确认：上一帧有效且同码才报 valid=1（滤掉单帧噪声） */
        if (key != 0xFF && g_last_valid && g_buf == g_last_code)
        {
            result.value = g_buf;
            result.valid = 1;
        }

        g_last_valid    = (u8)(key != 0xFF);
        g_last_code     = g_buf;
        if (key != 0xFF)
            g_rc_frame_tick = g_tick;   /* 记最近有效帧时间（判松开用） */

        g_done  = 0;
        g_state = WL531_STATE_IDLE;
    }
    return result;
}

/* ---- 虚拟键 10ms 扫描：一次点按只出一组按键事件 ---- */
void Wl531_Key_Scan_10ms(void)
{
    Wl531_Result res;
    u8 key;

    /* 已按住：先判超时松开，再按扫描周期累计长按计时 */
    if (g_rc_pressed)
    {
        if (Wl531_TickDelta(g_tick, g_rc_frame_tick) >= (RC_RELEASE_US / 50))
        {
            /* 松开：出 SHORT（未长按）-> RELEASE */
            if (!g_rc_long_done)
                Key_Inject(g_rc_short_evt[g_rc_key]);
            Key_Inject(g_rc_release_evt[g_rc_key]);
            g_rc_pressed = 0;
            return;
        }

        if (g_rc_tick < 0xFFFF)
            g_rc_tick++;
        if (g_rc_key == RC_KEY_CONFIRM && !g_rc_long_done &&
            g_rc_tick >= KEY_LONG_30S)
        {
            g_rc_long_done = 1;          /* 长按到达阈值立即触发 */
            Key_Inject(KEY_CONFIRM_LONG);
        }
    }

    res = Wl531_GetCode();
    if (!res.valid)
        return;

    key = Wl531_CheckFrame(res.value);
    if (key == 0xFF)
        return;

    if (!g_rc_pressed)
    {
        /* 新按下：出 PRESS 沿 */
        g_rc_pressed   = 1;
        g_rc_key       = key;
        g_rc_tick      = 0;
        g_rc_long_done = 0;
        Key_Inject(g_rc_press_evt[key]);
    }
    else if (key == g_rc_key)
    {
        /* 同一键重复帧：按住中，忽略（防一次按键解码多次） */
    }
    else
    {
        /* 按住中换键（异常）：先松开旧键再按新键 */
        if (!g_rc_long_done)
            Key_Inject(g_rc_short_evt[g_rc_key]);
        Key_Inject(g_rc_release_evt[g_rc_key]);
        g_rc_pressed   = 1;
        g_rc_key       = key;
        g_rc_tick      = 0;
        g_rc_long_done = 0;
        Key_Inject(g_rc_press_evt[key]);
    }
}
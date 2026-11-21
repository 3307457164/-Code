/**
 * @file    Wl531.c
 * @brief   WL531 无线解码模块 - Timer0 轮询版
 * @note    解码层出"有效帧"，虚拟键层把码流聚合成和物理按键一致的
 *          KeyEvent（PRESS -> SHORT/LONG -> RELEASE），一次点按只出一组。
 *          事件通过 Key_PushRemote() 进按键队列，main.c 一行不用改。
 *          2026-08-10：接入配对表 RcPair_Match —— 未配对的码完全忽略；
 *          学习模式下只吐原始 24bit 码、虚拟键层整体关闭。
 */

#include "Wl531.h"
#include "Debug.h"
#include "Key.h"
#include "RcPair.h"
#include <stdio.h>

/* ---- 虚拟键参数（10ms 扫描） ---- */
#define RC_RELEASE_US   400000    /* 无新帧 400ms 判松开（必须大于码流组间隔上限，遥控按住偶发超 150ms 会被误判松开→点动启停） */
#define RC_SHORT_US     100000    /* 短按判定：无新帧 100ms 出 SHORT（导航/滚轮快速响应；按住断流连发也走这里，确认键除外） */
#define RC_LEARN_DEDUP_US 150000  /* 学习模式按住去重 150ms（7d9ffdb 配对调试成功的参数）：若用 RC_RELEASE_US(400ms) 会把按住重复帧全滤掉，长按累计永远到不了 3s */
#define RC_CONFIRM_US   500000u   /* 同一个已配对码需在 500ms 内连续出现至少 2 帧 */
#define RC_KEY_CONFIRM  3         /* 确认键序号（唯一支持长按的键） */
#define RC_REPEAT_START_US   380000   /* 上下键按住 380ms 后开始重复 */
#define RC_REPEAT_INTERVAL_US 80000    /* 每 80ms 重复一次 */

/* 各按键对应的 KeyEvent（与 Key.h 枚举值一致） */
static const u8 code g_rc_press_evt[4] = {
    KEY_UP_PRESS, KEY_DOWN_PRESS, KEY_RETURN_PRESS, KEY_CONFIRM_PRESS
};
static const u8 code g_rc_short_evt[4] = {
    KEY_UP_SHORT, KEY_DOWN_SHORT, KEY_RETURN_SHORT, KEY_CONFIRM_SHORT
};
static const u8 code g_rc_release_evt[4] = {
    KEY_UP_RELEASE, KEY_DOWN_RELEASE, KEY_RETURN_RELEASE, KEY_CONFIRM_RELEASE
};

static Wl531_State volatile g_state;      /* 解码状态机 */
static u16                  g_last_tick;  /* 上次边沿 tick（50us） */
static u16 volatile         g_tick;       /* 50us 计数器 */
static u32 volatile         g_buf;        /* 24bit 码缓冲 */
static u8                   g_bit_count;  /* 已收位数 */
static u8 volatile          g_done;       /* 1=一帧解完待取 */
static u8                   g_prev_level; /* 上次电平 */
static u8                   g_first_edge; /* 是否收到过首边沿 */
static u8                   g_bit_pending; /* 已收到位高电平，等待低电平校验 */
static u8                   g_high_long;   /* 当前位高电平是否为长脉冲 */
static u16                  g_rc_frame_tick;      /* 最近有效帧的 tick（50us） */
static u8                   g_rc_pressed;          /* 虚拟键：有键按住 */
static u8                   g_rc_key;              /* 按住键序号 0..3 */
static u16                  g_rc_press_tick;      /* 按下时刻（50us 单位，真实时间） */
static u8                   g_rc_long_done;        /* 长按已触发 */
static u8                   g_rc_short_done;       /* 本段已出过 SHORT：一次按键只出一个，防重复触发 */
static u8                   g_learn_mode;          /* 1=学习模式 */
static u16                  g_rc_last_repeat;      /* 遥控重复事件计数 */
static u32                  g_rc_recent_code[2];   /* 最近两帧已配对码 */
static u16                  g_rc_recent_tick[2];   /* 最近两帧时间（50us） */
static u8                   g_rc_recent_count;     /* 已保存的候选数量 0~2 */

#define WL531_ABORT_FRAME() do { \
    g_state = WL531_STATE_IDLE; \
    g_bit_count = 0; \
    g_buf = 0; \
    g_bit_pending = 0; \
} while (0)

/**
 * @brief 无符号 tick 差值（自动处理回绕）
 * @param now  当前 tick
 * @param last 上次 tick
 * @return 差值
 */
static u16 Wl531_TickDelta(u16 now, u16 last)
{
    return now - last;
}

/**
 * @brief 初始化：GPIO 高阻 + Timer0 50us 轮询 + 状态复位
 */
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
    g_bit_count     = 0;
    g_done          = 0;
    g_prev_level    = 1;
    g_first_edge    = 0;
    g_bit_pending   = 0;
    g_high_long     = 0;
    g_rc_frame_tick = 0;
    g_rc_pressed    = 0;
    g_rc_key        = 0;
    g_rc_press_tick = 0;
    g_rc_long_done  = 0;
    g_rc_frame_tick = g_tick;   /* 学习去重基准 */
    g_rc_short_done = 0;
    g_rc_last_repeat = 0;
    g_rc_recent_count = 0;
    g_learn_mode    = 0;
}

/**
 * @brief 50us 轮询：电平边沿测宽 -> 同步头/数据位解码
 */
#pragma OPTIMIZE(8, SPEED)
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
                g_bit_pending = 0;
            }
            break;

        case WL531_STATE_SYNC:
        case WL531_STATE_DATA:
            if (level == 0) {
                if (width < (WL531_PULSE_MIN_US / 50) ||
                    width > (WL531_PULSE_MAX_US / 50)) {
                    WL531_ABORT_FRAME();
                    break;
                }
                g_high_long = (width >= (WL531_BIT_THRESH_US / 50)) ? 1 : 0;
                if (width >= (WL531_BIT_THRESH_US / 50))
                    g_buf |= ((u32)1 << g_bit_count);
                g_bit_count++;
                g_bit_pending = 1;
            }
            else {
                if (!g_bit_pending ||
                    width < (WL531_PULSE_MIN_US / 50) ||
                    width > (WL531_PULSE_MAX_US / 50) ||
                    ((width >= (WL531_BIT_THRESH_US / 50)) ? 1 : 0) == g_high_long) {
                    WL531_ABORT_FRAME();
                    break;
                }
                g_bit_pending = 0;
                if (g_bit_count >= WL531_CODE_BITS) {
                    g_state = WL531_STATE_DONE;
                    g_done  = 1;
                }
                else {
                    g_state = WL531_STATE_DATA;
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
            WL531_ABORT_FRAME();
        }
    }
}
#pragma OPTIMIZE(8, SIZE)

/**
 * @brief 取一帧有效码（正常模式）
 * @return 解码结果，valid=1 表示有新码
 * @note   首次按键要求最近三帧中至少两帧同码；同键按住后单帧有效
 */
Wl531_Result Wl531_GetCode(void)
{
    Wl531_Result result;
    u8 key;
    u16 now;

    result.value = 0;
    result.valid = 0;

    if (g_done)
    {
        now = g_tick;

        key = RcPair_Match(g_buf);
        if (key != 0xFF)
        {
            if (g_rc_pressed && key == g_rc_key)
            {
                result.valid = 1;
            }
            else if ((g_rc_recent_count != 0 &&
                      g_buf == g_rc_recent_code[0] &&
                      Wl531_TickDelta(now, g_rc_recent_tick[0]) <=
                          (RC_CONFIRM_US / 50)) ||
                     (g_rc_recent_count > 1 &&
                      g_buf == g_rc_recent_code[1] &&
                      Wl531_TickDelta(now, g_rc_recent_tick[1]) <=
                          (RC_CONFIRM_US / 50)))
            {
                result.valid = 1;
            }

            g_rc_recent_code[1] = g_rc_recent_code[0];
            g_rc_recent_tick[1] = g_rc_recent_tick[0];
            g_rc_recent_code[0] = g_buf;
            g_rc_recent_tick[0] = now;
            if (g_rc_recent_count < 2)
                g_rc_recent_count++;

            if (result.valid)
            {
                result.value    = g_buf;
                /* 只有确认后的匹配帧刷新"判松"时间。 */
                g_rc_frame_tick = now;
            }
        }
        g_done  = 0;
        g_state = WL531_STATE_IDLE;
    }
    return result;
}

/**
 * @brief 取学习模式原始 24bit 码（绕过 ID/键值校验）
 * @return 解码结果，valid=1 表示有新码
 */
Wl531_Result Wl531_GetLearnCode(void)
{
    Wl531_Result result;

    result.value = 0;
    result.valid = 0;

    if (g_done)
    {
        u16 now = g_tick;

        /* 按住去重：距上一有效帧 <150ms 视为同一次按住的重复帧，丢弃 */
        if (Wl531_TickDelta(now, g_rc_frame_tick) >= (RC_LEARN_DEDUP_US / 50))
        {
            result.value    = g_buf;
            result.valid    = 1;
            g_rc_frame_tick = now;
        }
        g_done  = 0;
        g_state = WL531_STATE_IDLE;
    }
    return result;
}

/**
 * @brief 设置学习模式开关
 * @param on 1=学习模式：只吐原始码、虚拟键层关闭；0=正常模式
 * @note   切换瞬间清掉半截帧和虚拟键状态，防止串扰
 */
void Wl531_SetLearnMode(u8 on)
{
    g_learn_mode = on ? 1 : 0;

    g_done          = 0;
    g_state         = WL531_STATE_IDLE;
    g_bit_count     = 0;
    g_buf           = 0;
    g_bit_pending   = 0;
    g_high_long     = 0;
    g_rc_pressed    = 0;
    g_rc_key        = 0;
    g_rc_press_tick = 0;
    g_rc_short_done = 0;
    g_rc_last_repeat = 0;
    g_rc_long_done  = 0;
    g_rc_recent_count = 0;
    g_rc_frame_tick = g_tick;   /* 学习去重基准 */
}

/**
 * @brief 虚拟键 10ms 扫描：一次点按只出一组按键事件
 * @note   学习模式下整体关闭（配对流程自己取原始码）
 */
void Wl531_Key_Scan_10ms(void)
{
    Wl531_Result res;
    u8 key;
    u16 gap;

    if (g_learn_mode)//学习模式下直接退出
        return;

    /* 已按住：先判短按/长按/完全松开 */
    if (g_rc_pressed)
    {
        gap = Wl531_TickDelta(g_tick, g_rc_frame_tick);

        /* 完全松开（点动停）：400ms 必须大于按住偶发断流上限，防误停。
         * 非确认键的 SHORT 已由 100ms 快速路径发出（g_rc_short_done=1），
         * 松开时只补 RELEASE，不能再发 SHORT，否则一次按键会触发两次。 */
        if (gap >= (RC_RELEASE_US / 50))
        {
            if (!g_rc_long_done && !g_rc_short_done)
            {
                Key_PushRemote(g_rc_short_evt[g_rc_key]);
            }
            Key_PushRemote(g_rc_release_evt[g_rc_key]);
            g_rc_pressed    = 0;
            g_rc_short_done = 0;
            g_rc_last_repeat = 0;
            return;
        }

        /* 短按快速响应：非确认键断流 100ms 即出 SHORT（导航/滚轮不等松开）；
         * 确认键长按=保存，SHORT 必须走 400ms 松开路径，防长按误进菜单 */
        if (!g_rc_short_done && g_rc_key != RC_KEY_CONFIRM &&
            gap >= (RC_SHORT_US / 50))
        {
            g_rc_short_done = 1;
            Key_PushRemote(g_rc_short_evt[g_rc_key]);
        }

        /* 长按按真实时间计（50us 单位）：KEY_LONG_TIME(200)=2 秒，主循环卡不卡都准 */
        if (g_rc_key == RC_KEY_CONFIRM && !g_rc_long_done &&
            Wl531_TickDelta(g_tick, g_rc_press_tick) >= (u16)(KEY_LONG_TIME * 200u))
        {
            g_rc_long_done = 1;          /* 长按到达阈值立即触发 */
            Key_PushRemote(KEY_CONFIRM_LONG);
        }
        /* 上下键按住重复：与物理键一致，200ms 后每 100ms 发一次 LONG */
        if (g_rc_key != RC_KEY_CONFIRM)
        {
            u16 held = Wl531_TickDelta(g_tick, g_rc_press_tick);

            if (held >= (u16)(RC_REPEAT_START_US / 50))
            {
                u16 n = (u16)((held - (u16)(RC_REPEAT_START_US / 50)) /
                              (u16)(RC_REPEAT_INTERVAL_US / 50));
                if (n != g_rc_last_repeat)
                {
                    g_rc_last_repeat = n;
                    if (g_rc_key == 0)
                        Key_PushRemote(KEY_UP_LONG);
                    else if (g_rc_key == 1)
                        Key_PushRemote(KEY_DOWN_LONG);
                }
            }
        }

    }

    res = Wl531_GetCode();
    if (!res.valid)
        return;

    key = RcPair_Match(res.value);
    if (key == 0xFF)
        return;

    if (!g_rc_pressed)
    {
        /* 新按下：出 PRESS 沿 */
        g_rc_pressed    = 1;
        g_rc_key        = key;
        g_rc_press_tick = g_tick;
        g_rc_long_done  = 0;
        g_rc_short_done = 0;
        g_rc_last_repeat = 0;
        TRACE_LOG(debug_trace2('R', (u8)('0' + key)));
        Key_PushRemote(g_rc_press_evt[key]);
    }
    else if (key == g_rc_key)
    {
        /* 同键重复帧：按住中一律忽略（不重新武装 SHORT）。
         * 遥控一次按键常连发多段码，段间间隔可能 >100ms，若重新武装会让
         * 一次按键触发两次 SHORT；与物理键"按住不重复触发"语义一致。 */
    }
    else
    {
        /* 按住中换键（异常）：先松开旧键再按新键 */
        if (!g_rc_long_done && !g_rc_short_done)
        {
            Key_PushRemote(g_rc_short_evt[g_rc_key]);
        }
        Key_PushRemote(g_rc_release_evt[g_rc_key]);
        g_rc_pressed    = 1;
        g_rc_key        = key;
        g_rc_press_tick = g_tick;
        g_rc_long_done  = 0;
        g_rc_short_done = 0;
        g_rc_last_repeat = 0;
        TRACE_LOG(debug_trace2('R', (u8)('0' + key)));
        Key_PushRemote(g_rc_press_evt[key]);
    }
}

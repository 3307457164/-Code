#include "LStateMachine_Running.h"
#include "Debug.h"
#include "OLED.h"
#include "Motor.h"
#include "Param.h"
#include "SysTick.h"
#include <stdio.h>

extern u8 g_lang_cn;

/* 时间显示：毫秒转 秒.十分位 */
#define RUN_SECS(ms)  (long)((ms) / 1000u), (u16)(((ms) % 1000u) / 100u)

static u8  g_run_mode;         /* 当前运行方向 */
static u8  g_status_tick;      /* 限位状态轮询计数 */
static u16 g_run_last_tick;    /* 上次采样 SysTick(1ms) */
static u32 g_run_elapsed_ms;   /* 累计运行时间(ms) */
static u32 g_slow_ms;          /* 缓行切换时间点(ms)，0=不切 */
static u32 g_run_timeout_ms;   /* 运行超时时间(ms) */
static u8  g_slow_done;        /* 1=已切换到缓行速度 */
static u8  g_disp_spd;         /* 界面显示的速度(Hz) */
static u8  g_run_paused;       /* 1=停止界面暂停中 */

/**
 * @brief 按记忆数据预估本次全速运行总时间
 * @return 预估总时间(ms)，0 表示数据异常/未记忆
 */
static u32 LRunning_PredTotalMs(void)
{
    u32 total_ms;
    u8  mem_freq;

    if (g_run_mode == LSM_RUN_OPEN)
    {
        total_ms = g_limit_slow_up_total_ms;
        mem_freq = g_limit_slow_up_freq;
    }
    else
    {
        total_ms = g_limit_slow_dn_total_ms;
        mem_freq = g_limit_slow_dn_freq;
    }

    if (total_ms == 0 || mem_freq == 0)
        return 0;
    if (total_ms > 3600000u)   /* 记忆时间异常(>1小时)，当作无记忆 */
        return 0;
    if (g_limit_run_spd == 0)
        return 0;

    /* 预估总时间 = 记忆总时间 x 记忆频率 / 当前运行速度 */
    return (u32)total_ms * mem_freq / g_limit_run_spd;
}

/**
 * @brief 计算固定 1 秒减速产生的门位移
 * @param total_ms 该方向整程标定时间(ms)
 * @param cal_freq 该方向整程标定频率(Hz)
 * @param slow_spd 该方向缓行频率(Hz)
 * @return 减速位移(cm)，已包含 20% 安全余量
 */
static u16 LRunning_CalcRampCm(u32 total_ms, u8 cal_freq, u8 slow_spd)
{
    u32 num;
    u32 den;
    u32 ramp;

    if (g_limit_door_height_cm == 0 || total_ms == 0 || cal_freq == 0)
        return 0;
    if (g_limit_run_spd == 0 || slow_spd == 0 || slow_spd >= g_limit_run_spd)
        return 0;

    /* D = H * (Frun + Fslow) * 1000 / (2 * Tcal_ms * Fcal) */
    num = (u32)g_limit_door_height_cm *
          ((u32)g_limit_run_spd + (u32)slow_spd) * 1000u;
    den = 2u * total_ms * (u32)cal_freq;
    if (den == 0)
        return 0;

    ramp = num / den;
    ramp = (ramp * 12u) / 10u;  /* 额外预留 20% */
    if (ramp > 65535u)
        ramp = 65535u;
    return (u16)ramp;
}

/**
 * @brief 计算本次运行的实际缓行切换比例
 * @note 用户设置的是稳定缓行距离，此处额外计入固定 1 秒减速位移
 */
static u16 LRunning_CalcSlowRatio(void)
{
    u16 height;
    u16 slow_cm;
    u16 ramp_cm;
    u32 switch_cm;

    height = g_limit_door_height_cm;
    if (height == 0)
        return 0;

    if (g_run_mode == LSM_RUN_OPEN)
    {
        slow_cm = g_limit_slow_up_cm;
        ramp_cm = LRunning_CalcRampCm(g_limit_slow_up_total_ms,
                                      g_limit_slow_up_freq,
                                      g_limit_slow_up_spd);
    }
    else
    {
        slow_cm = g_limit_slow_dn_cm;
        ramp_cm = LRunning_CalcRampCm(g_limit_slow_dn_total_ms,
                                      g_limit_slow_dn_freq,
                                      g_limit_slow_dn_spd);
    }

    switch_cm = (u32)slow_cm + (u32)ramp_cm;
    if (switch_cm >= (u32)height)
        return 0;

    return (u16)(1000u - switch_cm * 1000u / (u32)height);
}
/**
 * @brief 按记忆比例换算本次运行的缓行切换时间
 * @return 缓行时间点(ms)，0 表示数据异常/未记忆，整程全速
 */
static u32 LRunning_CalcSlowMs(void)
{
    u16 ratio;
    u32 pred_total;

    ratio = LRunning_CalcSlowRatio();
    pred_total = LRunning_PredTotalMs();
    if (pred_total == 0 || ratio == 0)
        return 0;
    if (pred_total >= 4294967u) /* 预估总时间过长，防乘比例溢出 u32 */
        return 0;

    /* 缓行时间 = 预估总时间 x 比例 / 1000 */
    return (u32)pred_total * ratio / 1000u;
}

/**
 * @brief 计算本次运行超时时间
 * @note  超时要包含缓行段：缓行速度低于运行速度时，最后一段实际耗时
 *        会按 运行速度/缓行速度 拉长，不能只按全速预估时间算。
 * @return 超时时间(ms)：无预估/数据异常固定 180 秒兜底
 */
static u32 LRunning_CalcTimeoutMs(void)
{
    u32 pred_full, full_ms, slow_full_ms, slow_ms, expected;
    u16 ratio;
    u8  slow_spd;

    pred_full = LRunning_PredTotalMs();
    if (pred_full == 0)
        return 180000u;
    if (pred_full >= 4294967u)   /* 防乘比例溢出 u32 */
        return 180000u;

    ratio = LRunning_CalcSlowRatio();
    if (g_run_mode == LSM_RUN_OPEN)
        slow_spd = g_limit_slow_up_spd;
    else
        slow_spd = g_limit_slow_dn_spd;

    /* 没有缓行段：按全速预估 x 1.5 */
    if (ratio == 0 || slow_spd == 0)
        return (u32)pred_full + (u32)pred_full / 2u;

    full_ms      = (u32)pred_full * ratio / 1000u;            /* 缓行前全速段 */
    slow_full_ms = (u32)pred_full * (1000u - ratio) / 1000u;  /* 缓行段按全速折算 */
    slow_ms      = (u32)slow_full_ms * g_limit_run_spd / slow_spd; /* 按慢速拉长 */

    expected = full_ms + slow_ms;
    return expected + expected / 2u;   /* 含缓行段总时间 x 1.5 */
}

/**
 * @brief 画限位 Running 界面，布局参考编码器 Running
 */
static void LRunning_Draw(void)
{
    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, RunIcon);
    OLED_ShowString(96, 0, (char *)(g_lang_cn ? "运行" : "Run"), OLED_8X16);

    if (g_run_mode == LSM_RUN_OPEN)
        OLED_ShowImage(48, 16, 32, 32, ArrowUpIcon);
    else
        OLED_ShowImage(48, 16, 32, 32, ArrowDownIcon);

    OLED_ShowString(0, 48, (char *)(g_lang_cn ? "速度:" : "Speed:"), OLED_8X16);
    OLED_ShowNum(64, 48, g_disp_spd, 3, OLED_8X16);
    OLED_ShowString(88, 48, (char *)"Hz", OLED_8X16);

    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 画停止暂停界面
 */
static void LRunning_DrawStop(void)
{
    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, StopIcon);
    OLED_DrawRect(48, 16, 32, 32, OLED_FILLED);

    OLED_ShowString(0, 48, (char *)(g_lang_cn ? "速度:" : "Speed:"), OLED_8X16);
    OLED_ShowNum(64, 48, 0, 3, OLED_8X16);
    OLED_ShowString(88, 48, (char *)"Hz", OLED_8X16);

    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 进入 Running，开始画运行界面
 */
void LRunning_Entry(void)
{
    g_status_tick = 0;
    LRunning_Draw();
}

/**
 * @brief 启动开门：正频率
 */
LSM_State_t LRunning_StartOpen(void)
{
    g_run_mode = LSM_RUN_OPEN;
    Motor_RunFreq((float)g_limit_run_spd);

    g_run_last_tick  = SysTick_GetTick();   /* 电机命令发完后开始计时 */
    g_run_elapsed_ms = 0;
    g_slow_done      = 0;
    g_run_paused     = 0;
    g_slow_ms        = LRunning_CalcSlowMs();
    g_run_timeout_ms = LRunning_CalcTimeoutMs();
    g_disp_spd       = g_limit_run_spd;
    APP_LOG(printf("运行 开门 速度=%uHz 稳定缓行=%ucm 减速补偿=%ucm 预估=%ld.%u秒 超时=%ld.%u秒\r\n",
           (u16)g_limit_run_spd, g_limit_slow_up_cm,
           LRunning_CalcRampCm(g_limit_slow_up_total_ms,
                               g_limit_slow_up_freq,
                               g_limit_slow_up_spd),
           RUN_SECS(LRunning_PredTotalMs()), RUN_SECS(g_run_timeout_ms)));
    return LSM_STATE_RUNNING;
}

/**
 * @brief 启动关门：负频率
 */
LSM_State_t LRunning_StartClose(void)
{
    g_run_mode = LSM_RUN_CLOSE;
    Motor_RunFreq(-(float)g_limit_run_spd);

    g_run_last_tick  = SysTick_GetTick();   /* 电机命令发完后开始计时 */
    g_run_elapsed_ms = 0;
    g_slow_done      = 0;
    g_run_paused     = 0;
    g_slow_ms        = LRunning_CalcSlowMs();
    g_run_timeout_ms = LRunning_CalcTimeoutMs();
    g_disp_spd       = g_limit_run_spd;
    APP_LOG(printf("运行 关门 速度=%uHz 稳定缓行=%ucm 减速补偿=%ucm 预估=%ld.%u秒 超时=%ld.%u秒\r\n",
           (u16)g_limit_run_spd, g_limit_slow_dn_cm,
           LRunning_CalcRampCm(g_limit_slow_dn_total_ms,
                               g_limit_slow_dn_freq,
                               g_limit_slow_dn_spd),
           RUN_SECS(LRunning_PredTotalMs()), RUN_SECS(g_run_timeout_ms)));
    return LSM_STATE_RUNNING;
}

/**
 * @brief 停止界面按同方向键：按当前进度继续运行
 * @note  未过缓行点按全速继续，已过缓行点直接按缓行速度继续
 */
static void LRunning_ResumeMotor(void)
{
    if (g_slow_done || (g_slow_ms > 0 && g_run_elapsed_ms >= g_slow_ms))
    {
        g_slow_done = 1;
        if (g_run_mode == LSM_RUN_OPEN)
        {
            Motor_RunFreq((float)g_limit_slow_up_spd);
            g_disp_spd = g_limit_slow_up_spd;
        }
        else
        {
            Motor_RunFreq(-(float)g_limit_slow_dn_spd);
            g_disp_spd = g_limit_slow_dn_spd;
        }
    }
    else
    {
        if (g_run_mode == LSM_RUN_OPEN)
            Motor_RunFreq((float)g_limit_run_spd);
        else
            Motor_RunFreq(-(float)g_limit_run_spd);
        g_disp_spd = g_limit_run_spd;
    }

    g_run_last_tick = SysTick_GetTick();
    g_run_paused    = 0;
    LRunning_Draw();
}

/**
 * @brief 停止界面按上键：同方向继续开门
 */
LSM_State_t LRunning_ResumeOpen(void)
{
    if (!g_run_paused || g_run_mode != LSM_RUN_OPEN)
        return LSM_STATE_RUNNING;   /* 运行中或方向不同：忽略 */

    LRunning_ResumeMotor();
    return LSM_STATE_RUNNING;
}

/**
 * @brief 停止界面按下键：同方向继续关门
 */
LSM_State_t LRunning_ResumeClose(void)
{
    if (!g_run_paused || g_run_mode != LSM_RUN_CLOSE)
        return LSM_STATE_RUNNING;   /* 运行中或方向不同：忽略 */

    LRunning_ResumeMotor();
    return LSM_STATE_RUNNING;
}

/**
 * @brief 返回键：运行中第一次按进停止页，停止页再按一次回 Work
 */
LSM_State_t LRunning_OnReturn(void)
{
    if (!g_run_paused)
    {
        Motor_StopFreq();
        g_run_paused = 1;
        LRunning_DrawStop();
        return LSM_STATE_RUNNING;
    }
    return LSM_STATE_WORK;
}

/**
 * @brief 到位/传感器丢失事件处理：回 Work
 */
LSM_State_t LRunning_OnComplete(void)
{
    if (g_run_paused)
        return LSM_STATE_RUNNING;   /* 停止页忽略到位事件 */
    return LSM_STATE_WORK;
}

/**
 * @brief Running 心跳：每 8ms 调用，约 100ms 轮询一次限位状态
 */
void LRunning_Tick(void)
{
    u16 st;
    u16 now;

    /* 停止界面：暂停计时，不轮询限位 */
    if (g_run_paused)
    {
        g_run_last_tick = SysTick_GetTick();
        return;
    }

    /* 用 1ms 心跳累计真实运行时间 */
    now = SysTick_GetTick();
    g_run_elapsed_ms += (u32)(u16)(now - g_run_last_tick);
    g_run_last_tick = now;

    /* 到达缓行时间点：切换到上/下缓行速度 */
    if (!g_slow_done && g_slow_ms > 0 && g_run_elapsed_ms >= g_slow_ms)
    {
        g_slow_done = 1;
        if (g_run_mode == LSM_RUN_OPEN)
        {
            Motor_RunFreq((float)g_limit_slow_up_spd);
            g_disp_spd = g_limit_slow_up_spd;
            APP_LOG(printf("运行 切缓行 已运行=%ld.%u秒 慢速=%uHz\r\n",
                   RUN_SECS(g_run_elapsed_ms), (u16)g_limit_slow_up_spd));
        }
        else
        {
            Motor_RunFreq(-(float)g_limit_slow_dn_spd);
            g_disp_spd = g_limit_slow_dn_spd;
            APP_LOG(printf("运行 切缓行 已运行=%ld.%u秒 慢速=%uHz\r\n",
                   RUN_SECS(g_run_elapsed_ms), (u16)g_limit_slow_dn_spd));
        }
        LRunning_Draw();
    }

    /* 运行超时保护：超过预估时间 1.5 倍强制停（无预估则固定 180 秒） */
    if (g_run_elapsed_ms >= g_run_timeout_ms)
    {
        Motor_StopFreq();
        APP_LOG(printf("运行 超时停 已运行=%ld.%u秒\r\n", RUN_SECS(g_run_elapsed_ms)));
        EnQueue(&event_queue, EVENT_RUN_COMPLETE);
        return;
    }

    if (++g_status_tick < 13)
        return;
    g_status_tick = 0;

    if (!Motor_GetRunStatus(&st))
        return;

    if (LSM_SENSOR_LOST_ACTIVE(st))
    {
        Motor_StopFreq();
        APP_LOG(printf("运行 传感器丢失停 已运行=%ld.%u秒\r\n", RUN_SECS(g_run_elapsed_ms)));
        EnQueue(&event_queue, EVENT_RUN_COMPLETE);
        return;
    }

    /* 限位触发：立即补读一次确认，滤掉单次误读/抖动 */
    if ((g_run_mode == LSM_RUN_OPEN && LSM_UP_LIMIT_ACTIVE(st)) ||
        (g_run_mode == LSM_RUN_CLOSE && LSM_DN_LIMIT_ACTIVE(st)))
    {
        if (!Motor_GetRunStatus(&st))
            return;
        if ((g_run_mode == LSM_RUN_OPEN && LSM_UP_LIMIT_ACTIVE(st)) ||
            (g_run_mode == LSM_RUN_CLOSE && LSM_DN_LIMIT_ACTIVE(st)))
        {
            Motor_StopFreq();
            APP_LOG(printf("运行 到限位停 方向=%s 已运行=%ld.%u秒\r\n",
                   (g_run_mode == LSM_RUN_OPEN) ? "开" : "关",
                   RUN_SECS(g_run_elapsed_ms)));
            EnQueue(&event_queue, EVENT_RUN_COMPLETE);
            return;
        }
    }
}

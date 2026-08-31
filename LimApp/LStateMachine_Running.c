#include "LStateMachine_Running.h"
#include "OLED.h"
#include "Motor.h"
#include "Param.h"
#include "SysTick.h"

extern u8 g_lang_cn;

static u8  g_run_mode;         /* 当前运行方向 */
static u8  g_status_tick;      /* 限位状态轮询计数 */
static u16 g_run_last_tick;    /* 上次采样 SysTick(1ms) */
static u32 g_run_elapsed_ms;   /* 累计运行时间(ms) */
static u32 g_slow_ms;          /* 缓行切换时间点(ms)，0=不切 */
static u8  g_slow_done;        /* 1=已切换到缓行速度 */
static u8  g_disp_spd;         /* 界面显示的速度(Hz) */

/**
 * @brief 按记忆比例换算本次运行的缓行切换时间
 * @return 缓行时间点(ms)，0 表示数据异常/未记忆，整程全速
 */
static u32 LRunning_CalcSlowMs(void)
{
    u32 total_ms;
    u16 ratio;
    u8  mem_freq;
    u32 pred_total;

    if (g_run_mode == LSM_RUN_OPEN)
    {
        total_ms = g_limit_slow_up_total_ms;
        ratio    = g_limit_slow_up_ratio;
        mem_freq = g_limit_slow_up_freq;
    }
    else
    {
        total_ms = g_limit_slow_dn_total_ms;
        ratio    = g_limit_slow_dn_ratio;
        mem_freq = g_limit_slow_dn_freq;
    }

    if (total_ms == 0 || ratio == 0 || mem_freq == 0)
        return 0;
    if (total_ms > 3600000u)   /* 记忆时间异常(>1小时)，不做缓行 */
        return 0;

    /* 预估总时间 = 记忆总时间 x 记忆频率 / 当前运行速度 */
    pred_total = (u32)total_ms * mem_freq / g_limit_run_spd;
    if (pred_total >= 4294967u) /* 预估总时间过长，防乘比例溢出 u32 */
        return 0;

    /* 缓行时间 = 预估总时间 x 比例 / 1000 */
    return (u32)pred_total * ratio / 1000u;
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
    g_slow_ms        = LRunning_CalcSlowMs();
    g_disp_spd       = g_limit_run_spd;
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
    g_slow_ms        = LRunning_CalcSlowMs();
    g_disp_spd       = g_limit_run_spd;
    return LSM_STATE_RUNNING;
}

/**
 * @brief 手动停止并回 Work
 */
LSM_State_t LRunning_OnReturn(void)
{
    Motor_StopFreq();
    return LSM_STATE_WORK;
}

/**
 * @brief 到位/传感器丢失事件处理：回 Work
 */
LSM_State_t LRunning_OnComplete(void)
{
    return LSM_STATE_WORK;
}

/**
 * @brief Running 心跳：每 8ms 调用，约 100ms 轮询一次限位状态
 */
void LRunning_Tick(void)
{
    u16 st;
    u16 now;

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
        }
        else
        {
            Motor_RunFreq(-(float)g_limit_slow_dn_spd);
            g_disp_spd = g_limit_slow_dn_spd;
        }
        LRunning_Draw();
    }

    if (++g_status_tick < 13)
        return;
    g_status_tick = 0;

    if (!Motor_GetRunStatus(&st))
        return;

    if (LSM_SENSOR_LOST_ACTIVE(st))
    {
        Motor_StopFreq();
        EnQueue(&event_queue, EVENT_RUN_COMPLETE);
        return;
    }

    if (g_run_mode == LSM_RUN_OPEN && LSM_UP_LIMIT_ACTIVE(st))
    {
        Motor_StopFreq();
        EnQueue(&event_queue, EVENT_RUN_COMPLETE);
        return;
    }

    if (g_run_mode == LSM_RUN_CLOSE && LSM_DN_LIMIT_ACTIVE(st))
    {
        Motor_StopFreq();
        EnQueue(&event_queue, EVENT_RUN_COMPLETE);
        return;
    }
}

#include "LStateMachine_Memory.h"
#include "Interlock.h"
#include "Debug.h"
#include "LStateMachine_Setup.h"
#include "LStateMachine_Running.h"
#include "OLED.h"
#include "Motor.h"
#include "LimitOutput.h"
#include "Param.h"
#include "SysTick.h"
#include <stdio.h>

extern u8 g_lang_cn;

#define LMEM_TIMEOUT_MS  180000u   /* 标定运行超时：实际转动 180 秒强制停 */
#define LMEM_MIN_CAL_MS  2000u     /* 最短有效标定时间：太短说明没走完全程 */
#define LMEM_DONE_TICKS  250u      /* 结果提示停留约 2 秒 */

static u8  g_mem_dir;         /* 当前运行方向 */
static u8  g_mem_moving;      /* 1=电机运行中 */
static u8  g_mem_paused;      /* 1=已暂停 */
static u32 g_mem_tick;        /* 累计运行时间(ms) */
static u16 g_mem_last_tick;   /* 上次采样 SysTick(1ms) */
static u8  g_mem_status_tick; /* 限位状态轮询计数 */
static u16 g_mem_done_tick;   /* 完成提示停留计数 */

/**
 * @brief 画标定初始提示
 */
static void LMemory_DrawPrompt(void)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(0, 16, (char *)"上键标定上行程", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"下键标定下行程", OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 16, (char *)"Up: Cal Open", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"Dn: Cal Close", OLED_8X16);
    }
    OLED_Update();
}

/**
 * @brief 画标定运行中界面
 */
static void LMemory_DrawRunning(void)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(0, 16, (char *)(g_mem_dir == LSM_RUN_OPEN ? "上行标定中..." : "下行标定中..."), OLED_8X16);
        OLED_ShowString(0, 48, (char *)"到限位自动记录", OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 16, (char *)(g_mem_dir == LSM_RUN_OPEN ? "Cal UP..." : "Cal DN..."), OLED_8X16);
        OLED_ShowString(0, 48, (char *)"Stop at limit", OLED_8X16);
    }
    OLED_Update();
}

/**
 * @brief 画暂停界面
 */
static void LMemory_DrawPaused(void)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(0, 16, (char *)"已暂停", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"同方向键继续", OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 16, (char *)"Paused", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"Same key resume", OLED_8X16);
    }
    OLED_Update();
}

/**
 * @brief 画标定完成/无效提示
 */
static void LMemory_DrawDone(u8 ok)
{
    OLED_Clear();
    if (ok)
    {
        OLED_ShowString(g_lang_cn ? 32 : 40, 24,
                        (char *)(g_lang_cn ? "标定成功" : "Cal OK"), OLED_8X16);
    }
    else if (g_lang_cn)
    {
        OLED_ShowString(32, 16, (char *)"标定无效", OLED_8X16);
        OLED_ShowString(24, 48, (char *)"请重新标定", OLED_8X16);
    }
    else
    {
        OLED_ShowString(24, 16, (char *)"Cal Invalid", OLED_8X16);
        OLED_ShowString(36, 48, (char *)"Try again", OLED_8X16);
    }
    OLED_Update();
}

/**
 * @brief 画运行超时提示
 */
static void LMemory_DrawTimeout(void)
{
    OLED_Clear();
    if (g_lang_cn)
        OLED_ShowString(0, 16, (char *)"运行超时", OLED_8X16);
    else
        OLED_ShowString(0, 16, (char *)"Timeout", OLED_8X16);
    OLED_Update();
}

/**
 * @brief 记录本次标定结果到待保存参数
 * @return 1=标定有效已记录 0=时间太短
 */
static u8 LMemory_Record(void)
{
    if (g_mem_tick < LMEM_MIN_CAL_MS)
        return 0;

    LSetup_SetTravelCalibration(g_mem_dir == LSM_RUN_OPEN ? 1 : 0,
                                g_mem_tick,
                                g_limit_cal_spd);
    return 1;
}

/**
 * @brief 进入行程标定界面
 */
void LMemory_Entry(void)
{
    g_mem_dir         = 0;
    g_mem_moving      = 0;
    g_mem_paused      = 0;
    g_mem_tick        = 0;
    g_mem_status_tick = 0;
    g_mem_done_tick   = 0;
    g_mem_last_tick   = SysTick_GetTick();
    LMemory_DrawPrompt();
}

/**
 * @brief 启动/继续运行
 */
static void LMemory_DrawAtLimit(void)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(16, 24,
                        (char *)(g_mem_dir == LSM_RUN_OPEN ?
                                 "上限位已标定" : "下限位已标定"),
                        OLED_8X16);
    }
    else
    {
        OLED_ShowString(16, 24,
                        (char *)(g_mem_dir == LSM_RUN_OPEN ?
                                 "Up limit set" : "Dn limit set"),
                        OLED_8X16);
    }
    OLED_Update();
}

static void LMemory_Start(u8 dir)
{
    u16 st;

    if (dir == LSM_RUN_OPEN && !Interlock_CanOpen())
        return;

    if (g_mem_done_tick)
        return;

    if (Motor_GetRunStatus(&st))
    {
        APP_LOG(printf("CAL START dir=%u st=%04X\r\n", (u16)dir, (u16)st));
        LimitOutput_Update(LSM_UP_LIMIT_ACTIVE(st), LSM_DN_LIMIT_ACTIVE(st));
        if ((dir == LSM_RUN_OPEN && LSM_UP_LIMIT_ACTIVE(st)) ||
            (dir == LSM_RUN_CLOSE && LSM_DN_LIMIT_ACTIVE(st)))
        {
            LMemory_DrawAtLimit();
            return;
        }
    }
    else
    {
        APP_LOG(printf("CAL START dir=%u status=FAIL\r\n", (u16)dir));
    }

    if (g_mem_moving)
        return;

    if (g_mem_paused && dir != g_mem_dir)
        return;   /* 方向锁定 */

    if (!g_mem_paused)
    {
        g_mem_tick        = 0;
        g_mem_status_tick = 0;
    }

    g_mem_dir    = dir;
    g_mem_moving = 1;
    g_mem_paused = 0;

    if (dir == LSM_RUN_OPEN)
        Motor_RunFreq((float)g_limit_cal_spd);
    else
        Motor_RunFreq(-(float)g_limit_cal_spd);

    LRunning_PositionStart(dir, g_limit_cal_spd);
    g_mem_last_tick = SysTick_GetTick();   /* 电机命令发完后开始计时 */
#if APP_LOG_ENABLE
#endif
    LMemory_DrawRunning();
}

/**
 * @brief 上键：标定开门
 */
LSM_State_t LMemory_OnKeyUp(void)
{
    if (!Param_LicenseUnlocked())
        return LSM_STATE_MEMORY;

#if APP_LOG_ENABLE
#endif
    LMemory_Start(LSM_RUN_OPEN);
    return LSM_STATE_MEMORY;
}

/**
 * @brief 下键：标定关门
 */
LSM_State_t LMemory_OnKeyDown(void)
{
    if (!Param_LicenseUnlocked())
        return LSM_STATE_MEMORY;

#if APP_LOG_ENABLE
#endif
    LMemory_Start(LSM_RUN_CLOSE);
    return LSM_STATE_MEMORY;
}

/**
 * @brief 确认键：标定流程不需要，忽略
 */
LSM_State_t LMemory_OnConfirm(void)
{
    return LSM_STATE_MEMORY;
}

/**
 * @brief 返回键：运行中暂停，暂停中取消
 */
LSM_State_t LMemory_OnReturn(void)
{
    if (g_mem_moving)
    {
        LRunning_PositionStop();
        Motor_StopFreq();
        g_mem_moving = 0;
        g_mem_paused = 1;
        LMemory_DrawPaused();
        return LSM_STATE_MEMORY;
    }

    LRunning_PositionStop();
    Motor_StopFreq();
    LSetup_KeepIndex();
    return LSM_STATE_SETUP;
}

/**
 * @brief 提示结束：继续标定另一个方向
 */
LSM_State_t LMemory_OnComplete(void)
{
    LMemory_DrawPrompt();
    return LSM_STATE_MEMORY;
}

/**
 * @brief 标定界面心跳
 */
void LMemory_Tick(void)
{
    u16 st;
    u16 now;
    u8  ok;

    LRunning_PositionTick();

    if (g_mem_done_tick)
    {
        if (++g_mem_done_tick >= LMEM_DONE_TICKS)
        {
            g_mem_done_tick = 0;
            EnQueue(&event_queue, EVENT_RUN_COMPLETE);
        }
        return;
    }

    if (!g_mem_moving)
    {
        g_mem_last_tick = SysTick_GetTick();
        return;
    }

    /* 用 1ms 系统心跳累加，避免 8ms 动画节拍带来的量化误差 */
    now = SysTick_GetTick();
    g_mem_tick += (u32)(u16)(now - g_mem_last_tick);
    g_mem_last_tick = now;

    /* 运行超时保护：限位未触发且转动时间到 180 秒，强制停并放弃本次标定 */
    if (g_mem_tick >= LMEM_TIMEOUT_MS)
    {
        LRunning_PositionStop();
        Motor_StopFreq();
        g_mem_moving = 0;
        g_mem_paused = 0;
        LMemory_DrawTimeout();
        g_mem_done_tick = 1;
        return;
    }

    if (++g_mem_status_tick < 13)
        return;
    g_mem_status_tick = 0;

    if (!Motor_GetRunStatus(&st))
        return;

    LimitOutput_Update(LSM_UP_LIMIT_ACTIVE(st), LSM_DN_LIMIT_ACTIVE(st));
    LRunning_ObserveLimits(g_mem_dir,
                           LSM_UP_LIMIT_ACTIVE(st),
                           LSM_DN_LIMIT_ACTIVE(st));

    /* 限位触发：立即补读一次确认，滤掉单次误读/抖动 */
    if ((g_mem_dir == LSM_RUN_OPEN && LSM_UP_LIMIT_ACTIVE(st)) ||
        (g_mem_dir == LSM_RUN_CLOSE && LSM_DN_LIMIT_ACTIVE(st)))
    {
        if (!Motor_GetRunStatus(&st))
            return;
        LimitOutput_Update(LSM_UP_LIMIT_ACTIVE(st), LSM_DN_LIMIT_ACTIVE(st));
        if ((g_mem_dir == LSM_RUN_OPEN && LSM_UP_LIMIT_ACTIVE(st)) ||
            (g_mem_dir == LSM_RUN_CLOSE && LSM_DN_LIMIT_ACTIVE(st)))
        {
            APP_LOG(printf("CAL LIMIT dir=%u st=%04X t=%lu ms\r\n",
                           (u16)g_mem_dir, (u16)st, (unsigned long)g_mem_tick));
            LRunning_PositionStop();
            Motor_StopFreq();
            LRunning_ObserveLimits(g_mem_dir,
                                   LSM_UP_LIMIT_ACTIVE(st),
                                   LSM_DN_LIMIT_ACTIVE(st));
            g_mem_moving = 0;
            g_mem_paused = 0;
            ok = LMemory_Record();
            APP_LOG(printf("CAL END t=%lu ms ok=%u\r\n",
                           (unsigned long)g_mem_tick, (u16)ok));
            LMemory_DrawDone(ok);
            g_mem_done_tick = 1;
        }
    }
}

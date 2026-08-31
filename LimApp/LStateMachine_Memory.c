#include "LStateMachine_Memory.h"
#include "LStateMachine_Setup.h"
#include "LStateMachine_Running.h"
#include "OLED.h"
#include "Motor.h"
#include "Param.h"
#include "SysTick.h"

extern u8 g_lang_cn;

#define LMEM_TIMEOUT_MS  180000u   /* 记忆运行超时：实际转动 180 秒强制停 */

static u8  g_mem_item;        /* 0=上缓行 1=下缓行 */
static u8  g_mem_dir;         /* 当前运行方向 */
static u8  g_mem_moving;      /* 1=电机运行中 */
static u8  g_mem_paused;      /* 1=已暂停 */
static u8  g_mem_recorded;    /* 1=已记录缓行点 */
static u32 g_mem_tick;        /* 累计运行时间(ms) */
static u32 g_mem_rec_tick;    /* 记录点运行时间(ms) */
static u16 g_mem_last_tick;   /* 上次采样 SysTick(1ms) */
static u8  g_mem_status_tick; /* 限位状态轮询计数 */
static u16 g_mem_done_tick;   /* 完成提示停留计数 */

/**
 * @brief 画记忆初始提示
 */
static void LMemory_DrawPrompt(void)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(0, 16, (char *)"按上下键运行", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"按确认键记录位置", OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 16, (char *)"Up/Dn to run", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"OK to record", OLED_8X16);
    }
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 画运行中界面
 */
static void LMemory_DrawRunning(void)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(0, 16, (char *)(g_mem_dir == LSM_RUN_OPEN ? "上行中..." : "下行中..."), OLED_8X16);
        OLED_ShowString(0, 48, (char *)(g_mem_item == 0 ? "确认记录上缓行" : "确认记录下缓行"), OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 16, (char *)(g_mem_dir == LSM_RUN_OPEN ? "Moving Up..." : "Moving Dn..."), OLED_8X16);
        OLED_ShowString(0, 48, (char *)(g_mem_item == 0 ? "OK record UpSlow" : "OK record DnSlow"), OLED_8X16);
    }
    OLED_UpdateArea(0, 0, 128, 64);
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
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 画已记录提示
 */
static void LMemory_DrawRecorded(void)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(0, 16, (char *)"已记录", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"继续到限位", OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 16, (char *)"Recorded", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"Run to limit", OLED_8X16);
    }
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 画完成/未记录提示
 */
static void LMemory_DrawDone(u8 ok)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(0, 16, (char *)(ok ? "记录完成" : "未记录"), OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 16, (char *)(ok ? "Memory OK" : "No record"), OLED_8X16);
    }
    OLED_UpdateArea(0, 0, 128, 64);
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
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 保存记忆结果
 */
static void LMemory_Save(void)
{
    u16 ratio = 0;

    if (g_mem_tick > 0 && g_mem_rec_tick <= g_mem_tick)
        ratio = (u16)((u32)g_mem_rec_tick * 1000u / g_mem_tick);

    /* 学习方向与缓行方向不一致时比例取反，保证记录点就是缓行点 */
    if ((g_mem_item == 0 && g_mem_dir == LSM_RUN_CLOSE) ||
        (g_mem_item == 1 && g_mem_dir == LSM_RUN_OPEN))
        ratio = (u16)(1000u - ratio);

    if (g_mem_item == 0)
    {
        g_limit_slow_up_ratio    = ratio;
        g_limit_slow_up_total_ms = g_mem_tick;
        g_limit_slow_up_freq     = g_limit_run_spd;
        /* 换算成显示用的上缓行高度(cm)：比例 x 门高 */
        g_limit_slow_up_cm = (u16)((u32)ratio * g_limit_door_height_cm / 1000u);
    }
    else
    {
        g_limit_slow_dn_ratio    = ratio;
        g_limit_slow_dn_total_ms = g_mem_tick;
        g_limit_slow_dn_freq     = g_limit_run_spd;
        /* 换算成显示用的下缓行高度(cm)：离下限剩余 = (1000 - 比例) x 门高 */
        g_limit_slow_dn_cm = (u16)((u32)(1000u - ratio) * g_limit_door_height_cm / 1000u);
    }
    Param_Save();
}

/**
 * @brief 设置记忆对象
 */
void LMemory_SetItem(u8 item)
{
    g_mem_item = item;
}

/**
 * @brief 进入记忆界面
 */
void LMemory_Entry(void)
{
    g_mem_dir        = 0;
    g_mem_moving     = 0;
    g_mem_paused     = 0;
    g_mem_recorded   = 0;
    g_mem_tick       = 0;
    g_mem_rec_tick   = 0;
    g_mem_status_tick = 0;
    g_mem_done_tick  = 0;
    g_mem_last_tick  = SysTick_GetTick();
    LMemory_DrawPrompt();
}

/**
 * @brief 启动/继续运行
 */
static void LMemory_Start(u8 dir)
{
    if (g_mem_moving)
        return;

    if (g_mem_paused && dir != g_mem_dir)
        return;   /* 方向锁定 */

    g_mem_dir    = dir;
    g_mem_moving = 1;
    g_mem_paused = 0;

    if (dir == LSM_RUN_OPEN)
        Motor_RunFreq((float)g_limit_run_spd);
    else
        Motor_RunFreq(-(float)g_limit_run_spd);

    g_mem_last_tick = SysTick_GetTick();   /* 电机命令发完后开始计时 */
    LMemory_DrawRunning();
}

/**
 * @brief 上键
 */
LSM_State_t LMemory_OnKeyUp(void)
{
    LMemory_Start(LSM_RUN_OPEN);
    return LSM_STATE_MEMORY;
}

/**
 * @brief 下键
 */
LSM_State_t LMemory_OnKeyDown(void)
{
    LMemory_Start(LSM_RUN_CLOSE);
    return LSM_STATE_MEMORY;
}

/**
 * @brief 确认键：记录当前运行时间
 */
LSM_State_t LMemory_OnConfirm(void)
{
    if (g_mem_moving && !g_mem_recorded)
    {
        g_mem_rec_tick = g_mem_tick;
        g_mem_recorded = 1;
        LMemory_DrawRecorded();
    }
    return LSM_STATE_MEMORY;
}

/**
 * @brief 返回键：运行中暂停，暂停中取消
 */
LSM_State_t LMemory_OnReturn(void)
{
    if (g_mem_moving)
    {
        Motor_StopFreq();
        g_mem_moving = 0;
        g_mem_paused = 1;
        LMemory_DrawPaused();
        return LSM_STATE_MEMORY;
    }

    Motor_StopFreq();
    LSetup_KeepIndex();
    return LSM_STATE_SETUP;
}

/**
 * @brief 记忆完成事件处理，回 Setup
 */
LSM_State_t LMemory_OnComplete(void)
{
    LSetup_KeepIndex();
    return LSM_STATE_SETUP;
}

/**
 * @brief 记忆界面心跳
 */
void LMemory_Tick(void)
{
    u16 st;
    u16 now;

    if (g_mem_done_tick)
    {
        if (++g_mem_done_tick >= 125)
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

    /* 运行超时保护：限位未触发且转动时间到 180 秒，强制停并放弃本次记忆 */
    if (g_mem_tick >= LMEM_TIMEOUT_MS)
    {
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

    if (LSM_SENSOR_LOST_ACTIVE(st) ||
        (g_mem_dir == LSM_RUN_OPEN && LSM_UP_LIMIT_ACTIVE(st)) ||
        (g_mem_dir == LSM_RUN_CLOSE && LSM_DN_LIMIT_ACTIVE(st)))
    {
        Motor_StopFreq();
        g_mem_moving = 0;
        g_mem_paused = 0;

        if (g_mem_recorded)
        {
            LMemory_Save();
            LMemory_DrawDone(1);
        }
        else
        {
            LMemory_DrawDone(0);
        }
        g_mem_done_tick = 1;
    }
}

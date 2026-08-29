#include "LStateMachine_Running.h"
#include "OLED.h"
#include "Motor.h"
#include "Param.h"

extern u8 g_lang_cn;

static u8  g_run_mode;         /* 当前运行方向 */
static u8  g_status_tick;      /* 限位状态轮询计数 */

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
    OLED_ShowNum(64, 48, g_limit_run_spd, 3, OLED_8X16);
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
    return LSM_STATE_RUNNING;
}

/**
 * @brief 启动关门：负频率
 */
LSM_State_t LRunning_StartClose(void)
{
    g_run_mode = LSM_RUN_CLOSE;
    Motor_RunFreq(-(float)g_limit_run_spd);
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

/**
 * @file    StateMachine_Work.c
 * @brief   工作模式 - 主界面
 *          上键 -> 进入 Running(开门)，下键 -> 进入 Running(关门)
 *          停止键在主界面无操作（停止逻辑在 Running 内）
 */

#include "StateMachine_Work.h"
#include "StateMachine_Running.h"
#include "OLED.h"

/* ---- 底部实时行 ---- */
static void Work_DrawBottom(void)
{
    OLED_ShowString(0, 48, "角度:", OLED_8X16);
    OLED_ShowString(70, 48, "速度:", OLED_8X16);
}

/* ---- 主界面 ---- */
static void Work_DrawMain(void)
{
    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, RollerDoorIcon);
    OLED_ShowString(96, 0, "工作", OLED_8X16);
    OLED_ShowString(0, 16, "上限角:", OLED_8X16);
    OLED_ShowString(0, 32, "下限角:", OLED_8X16);
    Work_DrawBottom();
    OLED_UpdateArea(0, 0, 128, 64);
}

/* ---- 进入 Work ---- */
void Work_Entry(void)
{
    Work_DrawMain();
}

/* ---- 实时角度 ---- */
void Work_ShowAngle(float ang)
{
    OLED_ShowFloatNum(40, 48, ang, 3, 1, OLED_6X8);
    OLED_UpdateArea(40, 48, 30, 8);
}

/* ---- 实时速度 ---- */
void Work_ShowSpeed(u16 speed)
{
    OLED_ShowNum(110, 48, speed, 3, OLED_6X8);
    OLED_UpdateArea(110, 48, 18, 8);
}

/* 已无动画，保留空壳（main.c 还在调 Work_AnimTick，避免改 main.c） */
void Work_AnimTick(void)
{
}

/* 上键：进入 Running（开门） */
AppState_t Work_OnKeyUp(void)
{
    g_run_mode = RUN_MODE_OPEN;
    return STATE_RUNNING;
}

/* 下键：进入 Running（关门） */
AppState_t Work_OnKeyDown(void)
{
    g_run_mode = RUN_MODE_CLOSE;
    return STATE_RUNNING;
}

/* 主界面没在运行，停止键无操作 */
AppState_t Work_OnStop(void)
{
    return STATE_WORK;
}

/* 锁键：TODO 密码输入 */
AppState_t Work_OnLock(void)
{
    /* TODO: 主界面下弹密码输入界面，密码对了抛 EVENT_PASSWORD_OK */
    return STATE_WORK;
}

AppState_t Work_OnPwdOk(void)
{
    return STATE_SETUP;
}
/**
 * @file    StateMachine_Work.c
 * @brief   工作态 - 工作主界面
 *          上下键 -> 进入 Running(开门/关门)
 *          长按确认键 -> 进入 Setup 设置态
 */

#include "StateMachine_Work.h"
#include "StateMachine_Running.h"
#include "OLED.h"
#include "Param.h"

/* ---- 底部信息行：Work / Running 界面共用 ---- */
static void Work_DrawBottom(void)
{
    OLED_ShowString(0, 48, (char *)(g_lang_cn ? "角度" : "Ang"), OLED_8X16);
    OLED_ShowString(72, 48, (char *)(g_lang_cn ? "速度" : "Spd"), OLED_8X16);
}

/* ---- 工作主界面 ---- */
static void Work_DrawMain(void)
{
    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, RollerDoorIcon);
    OLED_ShowString(96, 0, (char *)(g_lang_cn ? "工作" : "Work"), OLED_8X16);
    OLED_ShowString(0, 16, (char *)(g_lang_cn ? "上限角:" : "Upper:"), OLED_8X16);
    OLED_ShowString(0, 32, (char *)(g_lang_cn ? "下限角:" : "Lower:"), OLED_8X16);
    Work_DrawBottom();
	  OLED_ShowNum(104, 48, g_run_spd, 3, OLED_8X16);
    OLED_ShowFloatNum(56, 16, g_lim_up, 3, 1, OLED_8X16);
    OLED_ShowFloatNum(56, 32, g_lim_dn, 3, 1, OLED_8X16);
    OLED_UpdateArea(0, 0, 128, 64);
}

/* ---- 进入 Work ---- */
void Work_Entry(void)
{
    Work_DrawMain();
}

/* ---- 实时显示：主循环读到角度/速度后调用 ----
 *   仅 Work / Running 界面下刷新显示 */
void Work_ShowAngle(float ang)
{
    if (SM_GetState() != STATE_WORK && SM_GetState() != STATE_RUNNING)
        return;

    OLED_ShowFloatNum(32, 48, ang, 3, 1, OLED_8X16);
    OLED_UpdateArea(32, 48, 48, 16);
}

/* ---- 实时显示速度 ---- */
void Work_ShowSpeed(u16 speed)
{
    if (SM_GetState() != STATE_WORK && SM_GetState() != STATE_RUNNING)
        return;

    OLED_ShowNum(104, 48, speed, 3, OLED_8X16);
    OLED_UpdateArea(104, 48, 24, 16);
}
/* ---- 动画心跳：main.c 的 8ms 心跳会调用，暂无动画 ---- */
void Work_AnimTick(void)
{
}

/* ---- 返回键：工作态下无操作 ---- */
AppState_t Work_OnReturn(void)
{
    return STATE_WORK;
}

/* ---- 确认键：TODO 密码验证 ---- */
AppState_t Work_OnConfirm(void)
{
    /* TODO: 校验密码后发送 EVENT_PASSWORD_OK */
    return STATE_WORK;
}

AppState_t Work_OnPwdOk(void)
{
    return STATE_SETUP;
}

/* ---- 长按确认键：进入 Setup（Setup_Init 负责画界面）---- */
AppState_t Work_OnConfirmLong(void)
{
    return STATE_SETUP;
}
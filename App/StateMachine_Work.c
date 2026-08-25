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
#include "Motor.h"

/* ---- 角度不在限位内的警告显示 ---- */
#define WORK_WARN_TICKS 625    /* 警告停留约 5s（625 x 8ms） */

static float g_work_cur_angle; /* Work 态最近一次读到的电机角度 */
static u8    g_work_cur_valid; /* 1=当前角度缓存有效 */
static u8    g_work_warn_show; /* 1=正在显示角度警告 */
static u16   g_work_warn_tick; /* 警告显示计数 */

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

/* ---- 判断当前角度是否在上下限位行程内（支持跨 0/360 的限位） ---- */
static u8 Work_AngleInRange(float ang)
{
    float up = g_lim_up;
    float dn = g_lim_dn;

    while (up >= 360.0f) up -= 360.0f;
    while (up < 0.0f)    up += 360.0f;
    while (dn >= 360.0f) dn -= 360.0f;
    while (dn < 0.0f)    dn += 360.0f;
    while (ang >= 360.0f) ang -= 360.0f;
    while (ang < 0.0f)   ang += 360.0f;

    if (dn <= up)
        return (ang >= dn && ang <= up) ? 1 : 0;
    return (ang >= dn || ang <= up) ? 1 : 0;
}

/* ---- 是否能启动开关门：角度有效且落在限位范围内 ---- */
static u8 Work_CanMove(void)
{
    if (!g_work_cur_valid)
    {
        if (!Motor_GetPosition(&g_work_cur_angle))
            return 0;
        g_work_cur_valid = 1;
    }
    return Work_AngleInRange(g_work_cur_angle);
}

/* ---- 画角度警告界面 ---- */
static void Work_DrawWarn(void)
{
    OLED_Clear();
    OLED_ShowImage(48, 0, 32, 32, WarningIcon);
    if (g_lang_cn)
    {
        OLED_ShowString(0, 32, (char *)"当前角度不在限位", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"长按确认键进设置", OLED_8X16);
    }
    else
    {
        OLED_ShowString(16, 32, (char *)"Out of range", OLED_8X16);
        OLED_ShowString(12, 48, (char *)"Hold OK Setup", OLED_8X16);
    }
    OLED_UpdateArea(0, 0, 128, 64);
}

/* ---- 进入 Work ---- */
void Work_Entry(void)
{
    g_work_cur_valid = 0;
    g_work_warn_show = 0;
    g_work_warn_tick = 0;
    Work_DrawMain();
}

/* ---- 实时显示：主循环读到角度/速度后调用 ----
 *   仅 Work / Running 界面下刷新显示 */
void Work_ShowAngle(float ang)
{
    if (SM_GetState() != STATE_WORK && SM_GetState() != STATE_RUNNING)
        return;

    g_work_cur_angle = ang;
    g_work_cur_valid = 1;

    if (g_work_warn_show)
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
/* ---- 动画心跳：main.c 的 8ms 心跳会调用，用于警告倒计时 ---- */
void Work_AnimTick(void)
{
    if (SM_GetState() != STATE_WORK)
        return;
    if (!g_work_warn_show)
        return;

    if (++g_work_warn_tick >= WORK_WARN_TICKS)
    {
        g_work_warn_show = 0;
        g_work_warn_tick = 0;
        Work_DrawMain();
    }
}

/* ---- 返回键：工作态下无操作 ---- */
AppState_t Work_OnReturn(void)
{
    return STATE_WORK;
}

/* ---- 上键：角度不在限位内时禁止开门并显示警告 ---- */
AppState_t Work_OnKeyUp(void)
{
    if (g_work_warn_show)
        return STATE_WORK;

    if (!Work_CanMove())
    {
        g_work_warn_show = 1;
        g_work_warn_tick = 0;
        Work_DrawWarn();
        return STATE_WORK;
    }
    return Running_StartOpen();
}

/* ---- 下键：角度不在限位内时禁止关门并显示警告 ---- */
AppState_t Work_OnKeyDown(void)
{
    if (g_work_warn_show)
        return STATE_WORK;

    if (!Work_CanMove())
    {
        g_work_warn_show = 1;
        g_work_warn_tick = 0;
        Work_DrawWarn();
        return STATE_WORK;
    }
    return Running_StartClose();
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

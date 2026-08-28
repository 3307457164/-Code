#include "LStateMachine_Work.h"
#include "OLED.h"
#include "Param.h"

extern u8 g_lang_cn;

#define L_WARN_TICKS 625   /* 警告显示约 5 秒 */

static u8  g_warn_show;
static u16 g_warn_tick;

/**
 * @brief 判断参数是否设置完整
 */
static u8 L_CanRun(void)
{
    if (g_limit_door_height_cm == 0)
        return 0;
    if (g_limit_slow_up_cm == 0)
        return 0;
    if (g_limit_slow_dn_cm == 0)
        return 0;
    return 1;
}

/**
 * @brief 画限位 Work 主界面
 */
static void L_Work_DrawMain(void)
{
    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, RollerDoorIcon);
    OLED_ShowString(96, 0, (char *)(g_lang_cn ? "工作" : "Work"), OLED_8X16);

    OLED_ShowString(0, 16, (char *)(g_lang_cn ? "上缓行:" : "UpSlow:"), OLED_8X16);
    OLED_ShowNum(64, 16, g_limit_slow_up_cm, 3, OLED_8X16);
    OLED_ShowString(88, 16, (char *)"cm", OLED_8X16);

    OLED_ShowString(0, 32, (char *)(g_lang_cn ? "下缓行:" : "DnSlow:"), OLED_8X16);
    OLED_ShowNum(64, 32, g_limit_slow_dn_cm, 3, OLED_8X16);
    OLED_ShowString(88, 32, (char *)"cm", OLED_8X16);

    OLED_ShowString(0, 48, (char *)(g_lang_cn ? "速度:" : "Speed:"), OLED_8X16);
    OLED_ShowNum(64, 48, g_limit_run_spd, 3, OLED_8X16);
    OLED_ShowString(88, 48, (char *)"Hz", OLED_8X16);

    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 画参数未设置警告界面
 */
static void L_Warn_Draw(void)
{
    OLED_Clear();
    OLED_ShowImage(48, 0, 32, 32, WarningIcon);

    if (g_lang_cn)
    {
        OLED_ShowString(0, 32, (char *)"请先设置门高", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"长按确认进设置", OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 32, (char *)"Set door height", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"Hold OK Setup", OLED_8X16);
    }

    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 进入限位 Work 主界面
 */
void L_Work_Entry(void)
{
    g_warn_show = 0;
    g_warn_tick = 0;
    L_Work_DrawMain();
}

/**
 * @brief Work 态心跳
 */
void L_Work_Tick(void)
{
}

/**
 * @brief 进入警告界面
 */
void L_Warn_Entry(void)
{
    g_warn_show = 1;
    g_warn_tick = 0;
    L_Warn_Draw();
}

/**
 * @brief 警告界面心跳：5 秒后回 Work
 */
void L_Warn_Tick(void)
{
    if (!g_warn_show)
        return;

    if (++g_warn_tick >= L_WARN_TICKS)
    {
        g_warn_show = 0;
        g_warn_tick = 0;
        L_Work_Entry();
    }
}

/**
 * @brief Work 态上键
 */
L_State_t L_Work_OnUp(void)
{
    if (!L_CanRun())
        return L_STATE_WARN;
    return L_STATE_WORK;
}

/**
 * @brief Work 态下键
 */
L_State_t L_Work_OnDown(void)
{
    if (!L_CanRun())
        return L_STATE_WARN;
    return L_STATE_WORK;
}

/**
 * @brief 长按确认进入设置
 */
L_State_t L_Work_OnConfirmLong(void)
{
    return L_STATE_SETUP;
}
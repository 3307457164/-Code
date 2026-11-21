#include "LStateMachine_Work.h"
#include "LStateMachine_Running.h"
#include "OLED.h"
#include "Param.h"

extern u8 g_lang_cn;

#define LWARN_TICKS 625   /* 警告显示约 5 秒 */

static u8  g_warn_show;   /* 1=正在显示警告 */
static u16 g_warn_tick;   /* 警告显示计数 */

/**
 * @brief 判断限位模式参数是否设置完整
 * @return 1=可以运行 0=参数未设置
 */
static u8 LCanRun(void)
{
    /* 门高和上下行程标定完成才允许运行 */
    if (g_limit_door_height_cm < 50 || g_limit_door_height_cm > 999)
        return 0;
    if (g_limit_slow_up_total_ms == 0 || g_limit_slow_dn_total_ms == 0)
        return 0;
    return 1;
}

/**
 * @brief 画限位 Work 主界面
 */
static void LWork_DrawMain(void)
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

    OLED_Update();
}

/**
 * @brief 画参数未设置警告界面
 */
static void LWarn_Draw(void)
{
    OLED_Clear();
    OLED_ShowImage(48, 0, 32, 32, WarningIcon);
    if (g_lang_cn)
    {
        OLED_ShowString(8, 32, (char *)"请设置门高行程", OLED_8X16);
        OLED_ShowString(8, 48, (char *)"长按确认进设置", OLED_8X16);
    }
    else
    {
        OLED_ShowString(12, 32, (char *)"Set Ht/Travel", OLED_8X16);
        OLED_ShowString(12, 48, (char *)"Hold OK Setup", OLED_8X16);
    }
    OLED_Update();
}

/**
 * @brief 进入限位 Work 主界面
 */
void LWork_Entry(void)
{
    g_warn_tick = 0;
    if (!LCanRun())
    {
        g_warn_show = 1;
        LWarn_Draw();
        return;
    }

    g_warn_show = 0;
    LWork_DrawMain();
}

/**
 * @brief Work 态心跳：警告显示 5 秒后自动恢复主界面
 */
void LWork_Tick(void)
{
    if (!g_warn_show)
        return;

    if (!LCanRun())
        return;

    if (++g_warn_tick >= LWARN_TICKS)
    {
        g_warn_show = 0;
        g_warn_tick = 0;
        LWork_DrawMain();
    }
}

/**
 * @brief Work 态上键：参数未设置则显示警告，状态仍停留在 Work
 */
LSM_State_t LWork_OnUp(void)
{
    if (!Param_LicenseUnlocked())
        return LSM_STATE_WORK;

    if (g_warn_show)
        return LSM_STATE_WORK;

    if (!LCanRun())
    {
        g_warn_show = 1;
        g_warn_tick = 0;
        LWarn_Draw();
        return LSM_STATE_WORK;
    }

    return LRunning_StartOpen();
}

/**
 * @brief Work 态下键：参数未设置则显示警告，状态仍停留在 Work
 */
LSM_State_t LWork_OnDown(void)
{
    if (!Param_LicenseUnlocked())
        return LSM_STATE_WORK;

    if (g_warn_show)
        return LSM_STATE_WORK;

    if (!LCanRun())
    {
        g_warn_show = 1;
        g_warn_tick = 0;
        LWarn_Draw();
        return LSM_STATE_WORK;
    }

    return LRunning_StartClose();
}

/**
 * @brief 长按确认进入设置界面
 */
LSM_State_t LWork_OnConfirmLong(void)
{
    g_warn_show = 0;
    return LSM_STATE_SETUP;
}

#include "LStateMachine_Jog.h"
#include "Interlock.h"
#include "LStateMachine_Setup.h"
#include "LStateMachine_Running.h"
#include "Debug.h"
#include "Motor.h"
#include "LimitOutput.h"
#include "OLED.h"
#include "Param.h"
#include "SysTick.h"
#include <stdio.h>

extern u8 g_lang_cn;

#define LJOG_FREQ_HZ       50.0f
#define LJOG_STATUS_MS     50u

#define LJOG_ARROW_UP_X    32
#define LJOG_ARROW_DN_X    80
#define LJOG_ARROW_Y       40
#define LJOG_FRAME_SIZE    20
#define LJOG_FRAME_LEFT    30
#define LJOG_FRAME_RIGHT   78
#define LJOG_FRAME_Y       38
#define LJOG_FRAME_STEP    12

#define LJOG_MOVE_STOP     0
#define LJOG_MOVE_UP       1
#define LJOG_MOVE_DOWN     2

static u8  s_move_dir;
static u8  s_up_active;
static u8  s_dn_active;
static u8  s_read_ok;
static u8  s_status_pending;
static u16 s_status_tick;

static u8  s_frame_x;
static u8  s_frame_target;
static u8  s_frame_active;
static u8  s_frame_old_x;

/**
 * @brief 画一行限位状态
 */
static void LJog_DrawStatusLine(u8 y, u8 is_up)
{
    char *state;

    if (!s_read_ok)
        state = g_lang_cn ? (char *)"无效" : (char *)"FAIL";
    else if (is_up)
        state = s_up_active ? (char *)(g_lang_cn ? "已到" : "ON") :
                              (char *)(g_lang_cn ? "未到" : "OFF");
    else
        state = s_dn_active ? (char *)(g_lang_cn ? "已到" : "ON") :
                              (char *)(g_lang_cn ? "未到" : "OFF");

    if (g_lang_cn)
    {
        OLED_ShowString(0, y, (char *)(is_up ? "上限位:" : "下限位:"), OLED_8X16);
        OLED_ShowString(56, y, state, OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, y, (char *)(is_up ? "UP:" : "DN:"), OLED_8X16);
        OLED_ShowString(32, y, state, OLED_8X16);
    }
}

/**
 * @brief 刷新两行限位状态
 */
static void LJog_DrawStatus(void)
{
    OLED_ClearArea(0, 0, 128, 32);
    LJog_DrawStatusLine(0, 1);
    LJog_DrawStatusLine(16, 0);
    OLED_UpdateArea(0, 0, 128, 32);
}

/**
 * @brief 画上下方向图标和选择框
 */
static void LJog_DrawArrows(void)
{
    OLED_ShowImage(LJOG_ARROW_UP_X, LJOG_ARROW_Y, 16, 16, SetupArrowUpIcon);
    OLED_ShowImageFlipY(LJOG_ARROW_DN_X, LJOG_ARROW_Y, 16, 16, SetupArrowUpIcon);
    OLED_DrawRect(s_frame_x, LJOG_FRAME_Y, LJOG_FRAME_SIZE,
                  LJOG_FRAME_SIZE, OLED_UNFILLED);
}

/**
 * @brief 全屏重画
 */
static void LJog_DrawAll(void)
{
    OLED_Clear();
    LJog_DrawStatusLine(0, 1);
    LJog_DrawStatusLine(16, 0);
    s_frame_x = LJOG_FRAME_LEFT;
    s_frame_target = LJOG_FRAME_LEFT;
    s_frame_active = 0;
    s_frame_old_x = s_frame_x;
    LJog_DrawArrows();
    OLED_Update();
}

/**
 * @brief 更新缓存状态并在变化时刷新界面
 */
static void LJog_UpdateStatus(u16 st, u8 read_ok)
{
    u8 up = s_up_active;
    u8 dn = s_dn_active;
    u8 changed;

    if (read_ok)
    {
        up = LSM_UP_LIMIT_ACTIVE(st);
        dn = LSM_DN_LIMIT_ACTIVE(st);
    }
    changed = (up != s_up_active) || (dn != s_dn_active) ||
              (read_ok != s_read_ok);

    s_up_active = up;
    s_dn_active = dn;
    s_read_ok = read_ok;

    if (changed)
        LJog_DrawStatus();
}

/**
 * @brief 选择框切换动画
 */
static void LJog_FrameTick(void)
{
    u8 x0;
    u8 w;

    if (!s_frame_active || s_frame_x == s_frame_target)
    {
        s_frame_active = 0;
        return;
    }

    s_frame_old_x = s_frame_x;
    if (s_frame_x < s_frame_target)
    {
        s_frame_x = (u8)(s_frame_x + LJOG_FRAME_STEP);
        if (s_frame_x >= s_frame_target)
        {
            s_frame_x = s_frame_target;
            s_frame_active = 0;
        }
    }
    else
    {
        s_frame_x = (u8)(s_frame_x - LJOG_FRAME_STEP);
        if (s_frame_x <= s_frame_target)
        {
            s_frame_x = s_frame_target;
            s_frame_active = 0;
        }
    }

    x0 = (s_frame_old_x < s_frame_x) ? s_frame_old_x : s_frame_x;
    w = (u8)(((s_frame_old_x > s_frame_x) ? s_frame_old_x : s_frame_x) -
             x0 + LJOG_FRAME_SIZE);

    OLED_ClearArea(x0, LJOG_FRAME_Y, w, LJOG_FRAME_SIZE);
    OLED_ShowImage(LJOG_ARROW_UP_X, LJOG_ARROW_Y, 16, 16, SetupArrowUpIcon);
    OLED_ShowImageFlipY(LJOG_ARROW_DN_X, LJOG_ARROW_Y, 16, 16, SetupArrowUpIcon);
    OLED_DrawRect(s_frame_x, LJOG_FRAME_Y, LJOG_FRAME_SIZE,
                  LJOG_FRAME_SIZE, OLED_UNFILLED);
    OLED_UpdateArea(x0, LJOG_FRAME_Y, w, LJOG_FRAME_SIZE);
}

/**
 * @brief 停止点动
 */
static void LJog_Stop(void)
{
    if (s_move_dir != LJOG_MOVE_STOP)
    {
        s_move_dir = LJOG_MOVE_STOP;
        s_status_pending = 0;
        LRunning_PositionStop();
        Motor_FreqJogCancel();
        Motor_StopFreq();
    }
}

/**
 * @brief 尝试启动指定方向
 */
static void LJog_TryStart(u8 dir)
{
    u8 active;

    if (s_move_dir != LJOG_MOVE_STOP || !s_read_ok)
        return;
    if (dir == LJOG_MOVE_UP && !Interlock_CanOpen())
        return;

    active = (dir == LJOG_MOVE_UP) ? s_up_active : s_dn_active;
    if (active)
    {
        APP_LOG(printf("JOG BLOCK dir=%u\r\n", (u16)dir));
        return;
    }

    s_move_dir = dir;
    s_status_pending = 0;
    s_status_tick = SysTick_GetTick();

    if (dir == LJOG_MOVE_UP)
        Motor_FreqJogStart(LJOG_FREQ_HZ);
    else
        Motor_FreqJogStart(-LJOG_FREQ_HZ);
    LRunning_PositionStart((dir == LJOG_MOVE_UP) ?
                           LSM_RUN_OPEN : LSM_RUN_CLOSE,
                           (u8)LJOG_FREQ_HZ);
}
/**
 * @brief 进入电机点动页面
 */
void LJog_Entry(void)
{
    Motor_FreqJogCancel();
    LRunning_PositionStop();

    s_move_dir = LJOG_MOVE_STOP;
    s_up_active = 0;
    s_dn_active = 0;
    s_read_ok = 0;
    s_status_pending = 0;
    s_status_tick = SysTick_GetTick();
    s_frame_x = LJOG_FRAME_LEFT;
    s_frame_target = LJOG_FRAME_LEFT;
    s_frame_active = 0;
    s_frame_old_x = s_frame_x;

    LJog_DrawAll();
    Motor_StopFreq();
    s_status_pending = Motor_AsyncReadStatus();
}
/**
 * @brief 电机点动页面心跳
 */
void LJog_Tick(void)
{
    u16 st;
    u16 now;

    Motor_FreqJogPoll();
    LRunning_PositionTick();
    LJog_FrameTick();

    if (Motor_AsyncPollStatus(&st))
    {
        s_status_pending = 0;
        LJog_UpdateStatus(st, 1);
        LimitOutput_Update(s_up_active, s_dn_active);
        LRunning_ObserveLimits(
            (s_move_dir == LJOG_MOVE_UP) ? LSM_RUN_OPEN :
            ((s_move_dir == LJOG_MOVE_DOWN) ? LSM_RUN_CLOSE : 0),
            s_up_active,
            s_dn_active);

        if ((s_move_dir == LJOG_MOVE_UP && s_up_active) ||
            (s_move_dir == LJOG_MOVE_DOWN && s_dn_active))
        {
            APP_LOG(printf("JOG LIMIT dir=%u st=%04X\r\n",
                           (u16)s_move_dir, (u16)st));
            LJog_Stop();
        }
    }
    else if (s_status_pending && !Motor_AsyncBusy())
    {
        s_status_pending = 0;
        LJog_UpdateStatus(0, 0);
        if (s_move_dir != LJOG_MOVE_STOP)
            LJog_Stop();
    }

    now = SysTick_GetTick();
    if (!s_status_pending && !Motor_AsyncBusy() &&
        (u16)(now - s_status_tick) >= LJOG_STATUS_MS)
    {
        s_status_tick = now;
        s_status_pending = Motor_AsyncReadStatus();
    }
}
/**
 * @brief 上键按下：上行点动并切换选择框
 */
LSM_State_t LJog_OnUpPress(void)
{
    if (!Param_LicenseUnlocked())
        return LSM_STATE_JOG;

    if (s_move_dir != LJOG_MOVE_STOP)
        return LSM_STATE_JOG;

    s_frame_target = LJOG_FRAME_LEFT;
    s_frame_active = (s_frame_x != s_frame_target);
    LJog_TryStart(LJOG_MOVE_UP);
    return LSM_STATE_JOG;
}

/**
 * @brief 下键按下：下行点动并切换选择框
 */
LSM_State_t LJog_OnDownPress(void)
{
    if (!Param_LicenseUnlocked())
        return LSM_STATE_JOG;

    if (s_move_dir != LJOG_MOVE_STOP)
        return LSM_STATE_JOG;

    s_frame_target = LJOG_FRAME_RIGHT;
    s_frame_active = (s_frame_x != s_frame_target);
    LJog_TryStart(LJOG_MOVE_DOWN);
    return LSM_STATE_JOG;
}

/**
 * @brief 上键松开：停止上行点动
 */
LSM_State_t LJog_OnUpRelease(void)
{
    if (s_move_dir == LJOG_MOVE_UP)
        LJog_Stop();
    return LSM_STATE_JOG;
}

/**
 * @brief 下键松开：停止下行点动
 */
LSM_State_t LJog_OnDownRelease(void)
{
    if (s_move_dir == LJOG_MOVE_DOWN)
        LJog_Stop();
    return LSM_STATE_JOG;
}

/**
 * @brief 返回设置菜单
 */
LSM_State_t LJog_OnReturn(void)
{
    LJog_Stop();
    LSetup_KeepIndex();
    return LSM_STATE_SETUP;
}

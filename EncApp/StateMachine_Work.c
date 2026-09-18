/**
 * @file    StateMachine_Work.c
 * @brief   工作态 - 工作主界面
 *          上下键 -> 进入 Running(开门/关门)
 *          长按确认键 -> 进入 Setup 设置态
 */

#include "StateMachine_Work.h"
#include "Debug.h"
#include "StateMachine_Running.h"
#include "OLED.h"
#include "Param.h"
#include "Motor.h"
#include "SysTick.h"
#include <stdio.h>

/* ---- 角度不在限位内的警告显示 ---- */
#define WORK_WARN_TICKS 625    /* 警告停留约 5s（625 x 8ms） */
#define WORK_RANGE_TOL_DEG 1.0f   /* 启动允许超出端点 1.0°（应大于到位容差 RUN_POS_TOL_DEG 0.5°） */


static float g_work_cur_angle; /* Work 态最近一次读到的电机角度 */
static u8    g_work_cur_valid; /* 1=当前角度缓存有效 */
static u16   g_work_cur_tick;  /* 最近一次成功读到角度的时刻(ms)，判断缓存是否陈旧 */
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
    OLED_ShowFloatNum(56, 16, Param_AngleView(g_lim_up), 3, 1, OLED_8X16);
    OLED_ShowFloatNum(56, 32, Param_AngleView(g_lim_dn), 3, 1, OLED_8X16);
    OLED_UpdateArea(0, 0, 128, 64);
}

/* ---- 判断当前角度是否在上下限位行程内（支持跨 0/360 的限位） ---- */
static u8 Work_AngleInRange(float ang)
{
    float up = g_lim_up;
    float dn = g_lim_dn;
    float tol = WORK_RANGE_TOL_DEG;
    float dist, travel;

    while (up >= 360.0f) up -= 360.0f;
    while (up < 0.0f)    up += 360.0f;
    while (dn >= 360.0f) dn -= 360.0f;
    while (dn < 0.0f)    dn += 360.0f;

    /* 反向安装：把角度与限位镜像到正向安装坐标系，判定逻辑统一 */
    if (g_motor_rev)
    {
        up  = 360.0f - up;
        dn  = 360.0f - dn;
        ang = 360.0f - ang;
    }
    while (ang >= 360.0f) ang -= 360.0f;
    while (ang < 0.0f)    ang += 360.0f;

    /* 行程 = 从下限沿角度增大方向到上限的弧长 */
    travel = up - dn;
    if (travel < 0.0f)
        travel += 360.0f;

    /* 当前点相对下限的弧长 */
    dist = ang - dn;
    if (dist < 0.0f)
        dist += 360.0f;

    /* 允许落点比行程两端多出 tol 以内（例如超限 0.2° 仍可启动） */
    if (dist <= travel + tol)
        return 1;
    if (dist >= 360.0f - tol)
        return 1;
    return 0;
}

/* ---- 是否能启动开关门：角度有效且落在限位范围内 ---- */
static u8 Work_CanMove(void)
{
    if (!g_work_cur_valid)
    {
        if (!Motor_GetPosition(&g_work_cur_angle))
        {
            APP_LOG(printf("限位判定: 读角度失败 -> 禁止\r\n"));
            return 0;
        }
        g_work_cur_valid = 1;//读取成功置位1
        g_work_cur_tick  = SysTick_GetTick();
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
        if (Param_LimCalibrated())
            OLED_ShowString(0, 32, (char *)"当前角度不在限位", OLED_8X16);
        else
            OLED_ShowString(0, 32, (char *)"请设置上下限位", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"长按确认键进设置", OLED_8X16);
    }
    else
    {
        OLED_ShowString(16, 32, (char *)(Param_LimCalibrated() ? "Out of range" : "Set U/D Limit"), OLED_8X16);
        OLED_ShowString(12, 48, (char *)"Hold OK Setup", OLED_8X16);
    }
    OLED_UpdateArea(0, 0, 128, 64);
}

/* ---- 进入 Work ---- */
void Work_Entry(void)
{
    g_work_cur_valid = 0;
    g_work_warn_tick = 0;

    /* 上下限位未标定：Work 直接显示常驻警告，防乱按触发运行 */
    if (!Param_LimCalibrated())
    {
        g_work_warn_show = 1;
        Work_DrawWarn();
        return;
    }

    g_work_warn_show = 0;
    Work_DrawMain();
}

/* ---- 实时显示：主循环读到角度/速度后调用 ----
 *   仅 Work / Running 界面下刷新显示 */
void Work_ShowAngle(float ang)
{
    float ang_view;

    if (SM_GetState() != STATE_WORK && SM_GetState() != STATE_RUNNING)
        return;

    g_work_cur_angle = ang;   /* 内部仍用物理角度判断限位范围 */
    g_work_cur_valid = 1;
    g_work_cur_tick  = SysTick_GetTick();

    if (g_work_warn_show)
        return;

    ang_view = Param_AngleView(ang);   /* 反向安装镜像显示 */
    OLED_ShowFloatNum(32, 48, ang_view, 3, 1, OLED_8X16);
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

    if (!Param_LimCalibrated())
        return;   /* 未标定：警告常驻，不自动消失 */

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
    u8 can, cal;

    if (g_work_warn_show)
        return STATE_WORK;

    cal = Param_LimCalibrated();
    can = cal ? Work_CanMove() : 0;
    APP_LOG(printf("上键: 标定=%u 当前=%ld.%u 上=%ld.%u 下=%ld.%u 缓存龄=%ums -> %s\r\n",
           (u16)cal,
           (long)g_work_cur_angle, (u16)(g_work_cur_angle * 10.0f) % 10,
           (long)g_lim_up, (u16)(g_lim_up * 10.0f) % 10,
           (long)g_lim_dn, (u16)(g_lim_dn * 10.0f) % 10,
           (u16)(SysTick_GetTick() - g_work_cur_tick),
           can ? "允许" : "禁止"));

    if (!can)   /* 未标定限位也禁止启动 */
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
    u8 can, cal;

    if (g_work_warn_show)
        return STATE_WORK;

    cal = Param_LimCalibrated();
    can = cal ? Work_CanMove() : 0;
    APP_LOG(printf("下键: 标定=%u 当前=%ld.%u 上=%ld.%u 下=%ld.%u 缓存龄=%ums -> %s\r\n",
           (u16)cal,
           (long)g_work_cur_angle, (u16)(g_work_cur_angle * 10.0f) % 10,
           (long)g_lim_up, (u16)(g_lim_up * 10.0f) % 10,
           (long)g_lim_dn, (u16)(g_lim_dn * 10.0f) % 10,
           (u16)(SysTick_GetTick() - g_work_cur_tick),
           can ? "允许" : "禁止"));

    if (!can)   /* 未标定限位也禁止启动 */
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

/**
 * @brief 开机动画：动态进度条（3秒），带语言切换标题
 * @note  依赖外部全局标志 g_lang_cn（1=中文，0=英文）
 *        需要 delay_ms() 毫秒延时函数
 */
void OLED_BootAnimation(void)
{
    u8 i, progress;
    // 进度条参数（居中放置）
    u8 bar_x = 29, bar_y = 40, bar_w = 70, bar_h = 10;
		u8 num_x;
    // 1. 清屏并显示标题（根据语言切换）
    OLED_Clear();
    OLED_Update();

    if (g_lang_cn) {
        // 中文：7个汉字，每个16像素宽，总宽112
        u8 x = (128 - 7 * 16) / 2;   // x = 8
        OLED_ShowString(x, 10, "系统初始化...", OLED_8X16);
    } else {
        // 英文："System Init..." 共12个字符，每个8像素宽，总宽96
        u8 x = (128 - 12 * 8) / 2;   // x = 16
        OLED_ShowString(x, 10, "System Init...", OLED_8X16);
    }
    OLED_Update();

    // 2. 循环 60 帧，每帧 50ms → 总 3s
    for (i = 0; i < 60; i++) {
        progress = (i + 1) * 100 / 60;   // 进度 1% ~ 100%

        // 清除进度条区域（包括边框外围，避免残影）
        OLED_ClearArea(bar_x - 1, bar_y - 1, bar_w + 2, bar_h + 2);

        // 画边框（空心矩形）
        OLED_DrawRect(bar_x, bar_y, bar_w, bar_h, OLED_UNFILLED);

        // 画填充部分（实心矩形）
        if (progress > 0) {
            u8 fill_w = (u32)progress * bar_w / 100;
            if (fill_w > 0)
                OLED_DrawRect(bar_x, bar_y, fill_w, bar_h, OLED_FILLED);
        }

        // 显示百分比数字（右侧，三位补零）
        num_x = bar_x + bar_w + 2;
        OLED_ShowNum(num_x, bar_y, progress, 3, OLED_6X8);
        OLED_ShowChar(num_x + 3 * 6, bar_y, '%', OLED_6X8);

        // 刷新屏幕
        OLED_Update();
        delay_ms(30);   // 每帧延时
    }

    // 3. 动画结束，清屏（准备后续界面）
    OLED_Clear();
    OLED_Update();
}

	/**
 * @brief 全屏居中展示公司 Logo，停留 3 秒后清屏
 * @note  阻塞函数：期间不扫按键、不读电机角度、不刷新遥控，
 *        只在开机或确定空闲的时机调用
 */
void OLED_ShowLogo(void)
{
    u8 i;

    OLED_Clear();
    OLED_ShowImage(33, 0, 61, 64, logoData);
    OLED_Update();

    for (i = 0; i < 12; i++)      /* 12 x 250ms = 3 秒 */
        delay_ms(250);

    OLED_Clear();
    OLED_Update();

}
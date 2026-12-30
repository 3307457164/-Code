#include "LStateMachine_Running.h"
#include "Debug.h"
#include "OLED.h"
#include "Motor.h"
#include "LimitOutput.h"
#include "Interlock.h"
#include "Param.h"
#include "SysTick.h"
#include "Wtn6170.h"
#include <stdio.h>

extern u8 g_lang_cn;

/* 时间显示：毫秒转 秒.十分位 */
#define RUN_SECS(ms)  (long)((ms) / 1000u), (u16)(((ms) % 1000u) / 100u)

/* 机械模式没有角度反馈，反向启动前等待旧方向停稳 */
#define LRUN_REVERSE_WAIT_MS  800u

static u8  g_run_mode;         /* 当前运行方向 */
static u8  g_status_tick;      /* 限位状态轮询计数 */
static u16 g_run_last_tick;    /* 上次采样 SysTick(1ms) */
static u32 g_run_elapsed_ms;   /* 累计运行时间(ms) */
static u32 g_slow_ms;          /* 缓行切换时间点(ms)，0=不切 */
static u32 g_run_timeout_ms;   /* 运行超时时间(ms) */
static u8  g_slow_done;        /* 1=已切换到缓行速度 */
static u8  g_disp_spd;         /* 界面显示的速度(Hz) */
static u8  g_run_paused;       /* 1=停止界面暂停中 */
static u8  g_rev_pend;         /* 1=已停机，等待反向启动 */
static u8  g_rev_dir;          /* 待启动方向 */
static u16 g_rev_tick;         /* 停机开始时间 */

static u16 s_pos_milli;        /* 估算位置：0=下限位，1000=上限位 */
static u8  s_pos_valid;        /* 1=已建立位置基准 */
static u8  s_track_dir;        /* 当前估算方向 */
static u8  s_track_speed;      /* 当前估算速度(Hz) */
static u16 s_track_tick;       /* 上次位置积分时间 */
static u32 s_track_frac;       /* 位置积分余数 */

/**
 * @brief 返回当前方向整程标定的频率时间积
 */
static u32 LRunning_PositionDen(void)
{
    u32 total_ms;
    u8  freq;

    if (s_track_dir == LSM_RUN_OPEN)
    {
        total_ms = g_limit_slow_up_total_ms;
        freq = g_limit_slow_up_freq;
    }
    else
    {
        total_ms = g_limit_slow_dn_total_ms;
        freq = g_limit_slow_dn_freq;
    }

    if (total_ms == 0 || freq == 0)
        return 0;
    return total_ms * (u32)freq;
}

/**
 * @brief 按当前速度和时间累加估算位置
 */
static void LRunning_PositionTickInternal(void)
{
    u32 den;
    u32 num;
    u16 delta;
    u16 now;
    u16 dt;

    now = SysTick_GetTick();
    dt = (u16)(now - s_track_tick);
    s_track_tick = now;

    if (s_track_dir == 0 || s_track_speed == 0 || !s_pos_valid)
        return;

    den = LRunning_PositionDen();
    if (den == 0)
        return;

    num = s_track_frac + (u32)dt * s_track_speed * 1000u;
    delta = (u16)(num / den);
    s_track_frac = num % den;
    if (delta == 0)
        return;

    if (s_track_dir == LSM_RUN_OPEN)
    {
        if (delta >= (u16)(1000u - s_pos_milli))
            s_pos_milli = 1000;
        else
            s_pos_milli += delta;
    }
    else
    {
        if (delta >= s_pos_milli)
            s_pos_milli = 0;
        else
            s_pos_milli -= delta;
    }
}

void LRunning_PositionReset(void)
{
    s_pos_milli = 0;
    s_pos_valid = 0;
    s_track_dir = 0;
    s_track_speed = 0;
    s_track_tick = SysTick_GetTick();
    s_track_frac = 0;
}

void LRunning_PositionTick(void)
{
    LRunning_PositionTickInternal();
}

void LRunning_PositionStart(u8 dir, u8 speed)
{
    s_track_dir = dir;
    s_track_speed = speed;
    s_track_tick = SysTick_GetTick();
    s_track_frac = 0;
}

void LRunning_PositionSetSpeed(u8 speed)
{
    LRunning_PositionTickInternal();
    s_track_speed = speed;
    s_track_tick = SysTick_GetTick();
}

void LRunning_PositionStop(void)
{
    LRunning_PositionTickInternal();
    s_track_dir = 0;
    s_track_speed = 0;
    s_track_frac = 0;
    g_rev_pend = 0;
}

void LRunning_ObserveLimits(u8 dir, u8 upper, u8 lower)
{
    if (upper && !lower && (dir == 0 || dir == LSM_RUN_OPEN))
    {
        s_pos_milli = 1000;
        s_pos_valid = 1;
        s_track_frac = 0;
    }
    else if (lower && !upper && (dir == 0 || dir == LSM_RUN_CLOSE))
    {
        s_pos_milli = 0;
        s_pos_valid = 1;
        s_track_frac = 0;
    }
}

u8 LRunning_PositionValid(void)
{
    return s_pos_valid;
}

u16 LRunning_PositionGet(void)
{
    return s_pos_milli;
}

u8 LRunning_GetSpeedHz(void)
{
    return s_track_speed;
}

/**
 * @brief 按记忆数据预估本次全速运行总时间
 * @return 预估总时间(ms)，0 表示数据异常/未记忆
 */
static u32 LRunning_PredTotalMs(void)
{
    u32 total_ms;
    u8  mem_freq;

    if (g_run_mode == LSM_RUN_OPEN)
    {
        total_ms = g_limit_slow_up_total_ms;
        mem_freq = g_limit_slow_up_freq;
    }
    else
    {
        total_ms = g_limit_slow_dn_total_ms;
        mem_freq = g_limit_slow_dn_freq;
    }

    if (total_ms == 0 || mem_freq == 0)
        return 0;
    if (total_ms > 3600000u)   /* 记忆时间异常(>1小时)，当作无记忆 */
        return 0;
    if (g_limit_run_spd == 0)
        return 0;

    /* 预估总时间 = 记忆总时间 x 记忆频率 / 当前运行速度 */
    return (u32)total_ms * mem_freq / g_limit_run_spd;
}

/**
 * @brief 计算固定 1 秒减速产生的门位移
 * @param total_ms 该方向整程标定时间(ms)
 * @param cal_freq 该方向整程标定频率(Hz)
 * @param slow_spd 该方向缓行频率(Hz)
 * @return 减速位移(cm)，已包含 20% 安全余量
 */
static u16 LRunning_CalcRampCm(u32 total_ms, u8 cal_freq, u8 slow_spd)
{
    u32 num;
    u32 den;
    u32 ramp;

    if (g_limit_door_height_cm == 0 || total_ms == 0 || cal_freq == 0)
        return 0;
    if (g_limit_run_spd == 0 || slow_spd == 0 || slow_spd >= g_limit_run_spd)
        return 0;

    /* 位移公式：D = H * (Frun + Fslow) * 1000 / (2 * Tcal_ms * Fcal) */
    num = (u32)g_limit_door_height_cm *
          ((u32)g_limit_run_spd + (u32)slow_spd) * 1000u;
    den = 2u * total_ms * (u32)cal_freq;
    if (den == 0)
        return 0;

    ramp = num / den;
    ramp = (ramp * 12u) / 10u;  /* 额外预留 20% */
    if (ramp > 65535u)
        ramp = 65535u;
    return (u16)ramp;
}

/**
 * @brief 计算从目标限位开始的缓行切换距离（千分比）
 * @note 用户设置的是稳定缓行距离，此处额外计入固定 1 秒减速位移
 */
static u16 LRunning_CalcSwitchPos(void)
{
    u16 height;
    u16 slow_cm;
    u16 ramp_cm;
    u32 switch_cm;

    height = g_limit_door_height_cm;
    if (height == 0)
        return 0;

    if (g_run_mode == LSM_RUN_OPEN)
    {
        slow_cm = g_limit_slow_up_cm;
        ramp_cm = LRunning_CalcRampCm(g_limit_slow_up_total_ms,
                                      g_limit_slow_up_freq,
                                      g_limit_slow_up_spd);
    }
    else
    {
        slow_cm = g_limit_slow_dn_cm;
        ramp_cm = LRunning_CalcRampCm(g_limit_slow_dn_total_ms,
                                      g_limit_slow_dn_freq,
                                      g_limit_slow_dn_spd);
    }

    switch_cm = (u32)slow_cm + (u32)ramp_cm;
    if (switch_cm >= (u32)height)
        return 0;

    return (u16)(switch_cm * 1000u / (u32)height);
}

/**
 * @brief 计算全速运行段占整程的比例
 */
static u16 LRunning_CalcSlowRatio(void)
{
    u16 switch_pos = LRunning_CalcSwitchPos();

    if (switch_pos >= 1000)
        return 0;
    return (u16)(1000u - switch_pos);
}

/**
 * @brief 根据当前位置判断是否应进入缓行
 */
static u8 LRunning_PositionNeedsSlow(void)
{
    u16 switch_pos;

    if (!s_pos_valid)
        return 0;

    switch_pos = LRunning_CalcSwitchPos();
    if (switch_pos == 0)
        return 0;

    if (g_run_mode == LSM_RUN_OPEN)
        return (s_pos_milli >= (u16)(1000u - switch_pos)) ? 1 : 0;

    return (s_pos_milli <= switch_pos) ? 1 : 0;
}
/**
 * @brief 按记忆比例换算本次运行的缓行切换时间
 * @return 缓行时间点(ms)，0 表示数据异常/未记忆，整程全速
 */
static u32 LRunning_CalcSlowMs(void)
{
    u16 ratio;
    u32 pred_total;

    ratio = LRunning_CalcSlowRatio();
    pred_total = LRunning_PredTotalMs();
    if (pred_total == 0 || ratio == 0)
        return 0;
    if (pred_total >= 4294967u) /* 预估总时间过长，防乘比例溢出 u32 */
        return 0;

    /* 缓行时间 = 预估总时间 x 比例 / 1000 */
    return (u32)pred_total * ratio / 1000u;
}

/**
 * @brief 计算本次运行超时时间
 * @note  超时要包含缓行段：缓行速度低于运行速度时，最后一段实际耗时
 *        会按 运行速度/缓行速度 拉长，不能只按全速预估时间算。
 * @return 超时时间(ms)：无预估/数据异常固定 180 秒兜底
 */
static u32 LRunning_CalcTimeoutMs(void)
{
    u32 pred_full, full_ms, slow_full_ms, slow_ms, expected;
    u16 ratio;
    u8  slow_spd;

    pred_full = LRunning_PredTotalMs();
    if (pred_full == 0)
        return 180000u;
    if (pred_full >= 4294967u)   /* 防乘比例溢出 u32 */
        return 180000u;

    ratio = LRunning_CalcSlowRatio();
    if (g_run_mode == LSM_RUN_OPEN)
        slow_spd = g_limit_slow_up_spd;
    else
        slow_spd = g_limit_slow_dn_spd;

    /* 没有缓行段：按全速预估 x 1.5 */
    if (ratio == 0 || slow_spd == 0)
        return (u32)pred_full + (u32)pred_full / 2u;

    full_ms      = (u32)pred_full * ratio / 1000u;            /* 缓行前全速段 */
    slow_full_ms = (u32)pred_full * (1000u - ratio) / 1000u;  /* 缓行段按全速折算 */
    slow_ms      = (u32)slow_full_ms * g_limit_run_spd / slow_spd; /* 按慢速拉长 */

    expected = full_ms + slow_ms;
    return expected + expected / 2u;   /* 含缓行段总时间 x 1.5 */
}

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
        OLED_ShowImageFlipY(48, 16, 32, 32, ArrowUpIcon);

    OLED_ShowString(0, 48, (char *)(g_lang_cn ? "速度:" : "Speed:"), OLED_8X16);
    OLED_ShowNum(64, 48, g_disp_spd, 3, OLED_8X16);
    OLED_ShowString(88, 48, (char *)"Hz", OLED_8X16);

    OLED_Update();
}

/**
 * @brief 画停止暂停界面
 */
static void LRunning_DrawStop(void)
{
    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, StopIcon);
    OLED_DrawRect(48, 16, 32, 32, OLED_FILLED);

    OLED_ShowString(0, 48, (char *)(g_lang_cn ? "速度:" : "Speed:"), OLED_8X16);
    OLED_ShowNum(64, 48, 0, 3, OLED_8X16);
    OLED_ShowString(88, 48, (char *)"Hz", OLED_8X16);

    OLED_Update();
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
 * @brief 停机等待结束后启动指定方向
 */
static LSM_State_t LRunning_Command(u8 dir)
{
    u8 speed = g_limit_run_spd;
    u8 limits[2];

    if (!Param_LicenseUnlocked())
        return LSM_STATE_RUNNING;
    if (dir == LSM_RUN_OPEN && !Interlock_CanOpen())
        return LSM_STATE_WORK;

    LimitOutput_GetState(&limits[0], &limits[1]);
    if (limits[dir >> 1])
        return LSM_STATE_WORK;

    LRunning_PositionStop();
    g_rev_pend = 0;
    g_run_mode = dir;

    if (s_pos_valid && LRunning_PositionNeedsSlow())
    {
        speed = (dir == LSM_RUN_OPEN) ?
                g_limit_slow_up_spd : g_limit_slow_dn_spd;
        g_slow_done = 1;
    }
    else
    {
        g_slow_done = 0;
    }

    if (dir == LSM_RUN_OPEN)
        Wtn6170_PlayLang(VOICE_OPEN_DOOR, VOICE_OPEN_DOOR_EN);
    else
        Wtn6170_PlayLang(VOICE_CLOSE_DOOR, VOICE_CLOSE_DOOR_EN);

    Motor_RunFreq((dir == LSM_RUN_OPEN) ? (float)speed : -(float)speed);
    g_run_last_tick  = SysTick_GetTick();
    g_run_elapsed_ms = 0;
    g_run_paused     = 0;
    g_slow_ms        = LRunning_CalcSlowMs();
    g_run_timeout_ms = LRunning_CalcTimeoutMs();
    g_disp_spd       = speed;
    LRunning_PositionStart(dir, speed);
    LRunning_Draw();
    return LSM_STATE_RUNNING;
}

/**
 * @brief 请求指定方向：运行中反方向时先停机并等待稳定
 */
static LSM_State_t LRunning_RequestDir(u8 dir)
{
    if (g_run_paused)
        return LRunning_Command(dir);

    if (g_rev_pend)
    {
        if (g_rev_dir == dir)
            return LSM_STATE_RUNNING;

        return LRunning_Command(dir);   /* 取消待反向，恢复原方向 */
    }

    if (g_run_mode == dir)
        return LSM_STATE_RUNNING;

    LRunning_PositionStop();
    Motor_StopFreq();
    g_rev_pend = 1;
    g_rev_dir = dir;
    g_rev_tick = SysTick_GetTick();
    return LSM_STATE_RUNNING;
}

/**
 * @brief 启动开门：正频率
 */
LSM_State_t LRunning_StartOpen(void)
{
    return LRunning_Command(LSM_RUN_OPEN);
}

/**
 * @brief 启动关门：负频率
 */
LSM_State_t LRunning_StartClose(void)
{
    return LRunning_Command(LSM_RUN_CLOSE);
}

/**
 * @brief 上键：运行中先停稳再反向，停止页继续或反向
 */
LSM_State_t LRunning_ResumeOpen(void)
{
    return LRunning_RequestDir(LSM_RUN_OPEN);
}

/**
 * @brief 下键：运行中先停稳再反向，停止页继续或反向
 */
LSM_State_t LRunning_ResumeClose(void)
{
    return LRunning_RequestDir(LSM_RUN_CLOSE);
}

/**
 * @brief 返回键：运行中第一次按进停止页，停止页再按一次回 Work
 */
LSM_State_t LRunning_OnReturn(void)
{
    if (g_rev_pend)
    {
        g_rev_pend = 0;
        g_run_paused = 1;
        Wtn6170_PlayLang(VOICE_STOP, VOICE_STOP_EN);
        LRunning_DrawStop();
        return LSM_STATE_RUNNING;
    }

    if (!g_run_paused)
    {
        Motor_StopFreq();
        LRunning_PositionStop();
        g_run_paused = 1;
        Wtn6170_PlayLang(VOICE_STOP, VOICE_STOP_EN);
        LRunning_DrawStop();
        return LSM_STATE_RUNNING;
    }
    return LSM_STATE_WORK;
}

LSM_State_t LRunning_OnCloudStop(void)
{
    Motor_StopFreq();
    LRunning_PositionStop();
    g_rev_pend = 0;
    g_run_paused = 1;
    Wtn6170_PlayLang(VOICE_STOP, VOICE_STOP_EN);
    return LSM_STATE_WORK;
}

u8 LRunning_GetMode(void)
{
    return (g_run_paused || g_rev_pend) ? 0 : g_run_mode;
}

/**
 * @brief 到位/传感器丢失事件处理：回 Work
 */
LSM_State_t LRunning_OnComplete(void)
{
    if (g_run_paused)
        return LSM_STATE_RUNNING;   /* 停止页忽略到位事件 */
    LRunning_PositionStop();
    g_rev_pend = 0;
    return LSM_STATE_WORK;
}

/**
 * @brief Running 心跳：每 8ms 调用，约 100ms 轮询一次限位状态
 */
void LRunning_Tick(void)
{
    u16 st;
    u16 now;

    if (g_rev_pend)
    {
        now = SysTick_GetTick();
        if ((u16)(now - g_rev_tick) >= LRUN_REVERSE_WAIT_MS)
        {
            u8 dir = g_rev_dir;
            g_rev_pend = 0;
            (void)LRunning_Command(dir);
        }
        else
        {
            g_run_last_tick = now;
        }
        return;
    }

    /* 停止界面：暂停计时，不轮询限位 */
    if (g_run_paused)
    {
        g_run_last_tick = SysTick_GetTick();
        return;
    }

    /* 用 1ms 心跳累计真实运行时间 */
    now = SysTick_GetTick();
    g_run_elapsed_ms += (u32)(u16)(now - g_run_last_tick);
    g_run_last_tick = now;
    LRunning_PositionTick();

    /* 有位置基准时按剩余距离切换缓行，否则使用时间兜底 */
    if (!g_slow_done &&
        ((s_pos_valid && LRunning_PositionNeedsSlow()) ||
         (!s_pos_valid && g_slow_ms > 0 && g_run_elapsed_ms >= g_slow_ms)))
    {
        g_slow_done = 1;
        if (g_run_mode == LSM_RUN_OPEN)
        {
            Motor_RunFreq((float)g_limit_slow_up_spd);
            g_disp_spd = g_limit_slow_up_spd;
        }
        else
        {
            Motor_RunFreq(-(float)g_limit_slow_dn_spd);
            g_disp_spd = g_limit_slow_dn_spd;
        }
        LRunning_PositionSetSpeed(g_disp_spd);
        LRunning_Draw();
    }

    /* 运行超时保护：超过预估时间 1.5 倍强制停（无预估则固定 180 秒） */
    if (g_run_elapsed_ms >= g_run_timeout_ms)
    {
        Motor_StopFreq();
        LRunning_PositionStop();
        EnQueue(&event_queue, EVENT_RUN_COMPLETE);
        return;
    }

    if (++g_status_tick < 13)
        return;
    g_status_tick = 0;

    if (!Motor_GetRunStatus(&st))
        return;

    LimitOutput_Update(LSM_UP_LIMIT_ACTIVE(st), LSM_DN_LIMIT_ACTIVE(st));
    LRunning_ObserveLimits(g_run_mode,
                           LSM_UP_LIMIT_ACTIVE(st),
                           LSM_DN_LIMIT_ACTIVE(st));

    /* 限位触发：立即补读一次确认，滤掉单次误读/抖动 */
    if ((g_run_mode == LSM_RUN_OPEN && LSM_UP_LIMIT_ACTIVE(st)) ||
        (g_run_mode == LSM_RUN_CLOSE && LSM_DN_LIMIT_ACTIVE(st)))
    {
        if (!Motor_GetRunStatus(&st))
            return;
        LimitOutput_Update(LSM_UP_LIMIT_ACTIVE(st), LSM_DN_LIMIT_ACTIVE(st));
        if ((g_run_mode == LSM_RUN_OPEN && LSM_UP_LIMIT_ACTIVE(st)) ||
            (g_run_mode == LSM_RUN_CLOSE && LSM_DN_LIMIT_ACTIVE(st)))
        {
            Motor_StopFreq();
            LRunning_PositionStop();
            LRunning_ObserveLimits(g_run_mode,
                                   LSM_UP_LIMIT_ACTIVE(st),
                                   LSM_DN_LIMIT_ACTIVE(st));
            EnQueue(&event_queue, EVENT_RUN_COMPLETE);
            return;
        }
    }
}

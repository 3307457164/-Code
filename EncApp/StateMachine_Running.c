/**
 * @file    StateMachine_Running.c
 * @brief   运行状态 - 开门/关门/停止界面（视频播放器风格）
 *          开门：左上两根竖条 + "运行"，中间大上箭头
 *          关门：同上，中间大下箭头
 *          停止：左上暂停三角，右上无字，中间大正方形（按停止停留，不切回主界面）
 *          电机到位(EVENT_RUN_COMPLETE) -> 回 Work 主界面
 */

#include "StateMachine_Running.h"
#include "StateMachine_Work.h"
#include "OLED.h"
#include "Param.h"
#include "Wtn6170.h"
#include "SysTick.h"
#include <stdio.h>

#define RUN_DEBUG 1   /* 1=打印运行判定日志，定位偶发提前停 */

/* 运行模式：Work_OnKeyUp/Work_OnKeyDown 进入前设置 */
static u8 g_run_mode = RUN_MODE_OPEN;

/* ---- 到位判定参数 ---- */
#define RUN_POS_TOL_DEG     0.5f    /* 误差阈值，实际启停可放宽到 1.0 */
#define RUN_POS_HOLD_CNT    3       /* 连续几次在阈值内才认为到位 */
#define RUN_POS_TIMEOUT_MS  60000   /* 兜底超时：60 秒 */

static u8    g_pos_run_act;      /* 1=正在等待到位 */
static float g_pos_target;       /* 目标角度 */
static u8    g_pos_arrive_cnt;   /* 连续到位计数 */
static u16   g_pos_run_tick;     /* 启动时刻 */
static u16   g_vfd_tgt_tick;     /* VFD 目标角打印节拍 */

static float g_last_pos;      /* 上一拍位置 */
static u8    g_pos_stable_cnt;/* 连续静止计数 */

/*缓行状态变量*/
static float g_pos_slow_spd;      /* 缓行速度（带方向） */
static float g_pos_slow_deg;      /* 缓行开始角度 */
static u8    g_slow_switched;     /* 1=already switched to slow */

/* ---- 运行中反向：先停机等稳再换向 ---- */
static u8    g_rev_pend;     /* 1=正在等待停稳后换向 */
static u8    g_rev_dir;      /* 1=待开门 2=待关门 */
static u16   g_rev_tick;     /* 等待开始时刻 */
static u8    g_rev_still;    /* 连续静止拍数 */
static float g_rev_last;     /* 上一拍位置(负值=还没记录) */

/* ---- 启动开门：由转换表直接调用，参数自己定 ---- */
AppState_t Running_StartOpen(void)
{
    float range, deg_per_cm;

#if RUN_DEBUG
    if (g_pos_run_act)
        printf("!! 运行中再次触发开门: 旧目标=%ld.%u 已切缓行=%u\r\n",
               (long)g_pos_target, (u16)(g_pos_target * 10.0f) % 10,
               (u16)g_slow_switched);
#endif

    if (g_pos_run_act)
    {
        if (g_rev_pend && g_rev_dir == 1)
            return STATE_RUNNING;          /* 已经在等开门了 */

        if (g_rev_pend)                    /* 又按回原方向：取消等待继续跑 */
        {
            g_rev_pend = 0;
            g_pos_run_act = 0;
        }
        else if (g_run_mode == RUN_MODE_OPEN)
            return STATE_RUNNING;          /* 同方向重复按：忽略，不重发全速 */
        else
        {
            Motor_Stop();                  /* 反方向：先停，等门停稳再起步 */
            g_rev_pend  = 1;
            g_rev_dir   = 1;
            g_rev_tick  = SysTick_GetTick();
            g_rev_still = 0;
            g_rev_last  = -1.0f;
            printf("反向: 先停机等稳 旧目标=%ld.%u\r\n",
                   (long)g_pos_target, (u16)(g_pos_target * 10.0f) % 10);
            return STATE_RUNNING;
        }
    }

    if (g_run_mode != RUN_MODE_OPEN)
    {
        g_run_mode = RUN_MODE_OPEN;
        Running_Entry();
    }

    g_pos_target     = g_lim_up;
    g_pos_run_act    = 1;
    g_pos_arrive_cnt = 0;
    g_last_pos       = 0.0f;
    g_pos_stable_cnt = 0;
    g_pos_run_tick   = SysTick_GetTick();
    g_slow_switched  = 0;

    /* 真实门行程角度：取上/下限之间的短弧(<=180度)，缓行距离 cm 才按门高真实比例换算 */
    range = g_lim_up - g_lim_dn;
    if (range < 0.0f)
        range += 360.0f;
    if (range > 180.0f)
        range = 360.0f - range;
    if (range <= 0.5f)
        range = 360.0f;   /* 上下限几乎重合的异常兜底 */

    /* cm → 角度 */
    if (g_door_height_cm > 0)
        deg_per_cm = range / (float)g_door_height_cm;
    else
        deg_per_cm = 1.0f;

    g_pos_slow_spd = (float)g_slow_up_spd;                  /* 开门缓行速度，正 */
    g_pos_slow_deg = (float)g_slow_up_dist * deg_per_cm;    /* 缓行距离换算成角度 */

#if RUN_DEBUG
    printf("开门 目标=%ld.%u 缓行=%ld.%u\r\n",
           (long)g_pos_target, (u16)(g_pos_target * 10.0f) % 10,
           (long)g_pos_slow_deg, (u16)(g_pos_slow_deg * 10.0f) % 10);
#endif

    Wtn6170_PlayLang(VOICE_OPEN_DOOR, VOICE_OPEN_DOOR_EN);   /* 开门语音 */

    Motor_RunToPos((float)g_run_spd, g_pos_target);
    OLED_ShowNum(104, 48, g_run_spd, 3, OLED_8X16);
    OLED_UpdateArea(104, 48, 24, 16);

    return STATE_RUNNING;
}

/* ---- 启动关门 ---- */
AppState_t Running_StartClose(void)
{
    float range, deg_per_cm;

#if RUN_DEBUG
    if (g_pos_run_act)
        printf("!! 运行中再次触发关门: 旧目标=%ld.%u 已切缓行=%u\r\n",
               (long)g_pos_target, (u16)(g_pos_target * 10.0f) % 10,
               (u16)g_slow_switched);
#endif

    if (g_pos_run_act)
    {
        if (g_rev_pend && g_rev_dir == 2)
            return STATE_RUNNING;          /* 已经在等关门了 */

        if (g_rev_pend)                    /* 又按回原方向：取消等待继续跑 */
        {
            g_rev_pend = 0;
            g_pos_run_act = 0;
        }
        else if (g_run_mode == RUN_MODE_CLOSE)
            return STATE_RUNNING;          /* 同方向重复按：忽略，不重发全速 */
        else
        {
            Motor_Stop();                  /* 反方向：先停，等门停稳再起步 */
            g_rev_pend  = 1;
            g_rev_dir   = 2;
            g_rev_tick  = SysTick_GetTick();
            g_rev_still = 0;
            g_rev_last  = -1.0f;
            printf("反向: 先停机等稳 旧目标=%ld.%u\r\n",
                   (long)g_pos_target, (u16)(g_pos_target * 10.0f) % 10);
            return STATE_RUNNING;
        }
    }

    if (g_run_mode != RUN_MODE_CLOSE)
    {
        g_run_mode = RUN_MODE_CLOSE;
        Running_Entry();
    }

    g_pos_target     = g_lim_dn;
    g_pos_run_act    = 1;
    g_pos_arrive_cnt = 0;
    g_last_pos       = 0.0f;
    g_pos_stable_cnt = 0;
    g_pos_run_tick   = SysTick_GetTick();
    g_slow_switched  = 0;

    /* 行程角度与开门共用同一组上下限位 */
    /* 真实门行程角度：取上/下限之间的短弧(<=180度)，缓行距离 cm 才按门高真实比例换算 */
    range = g_lim_up - g_lim_dn;
    if (range < 0.0f)
        range += 360.0f;
    if (range > 180.0f)
        range = 360.0f - range;
    if (range <= 0.5f)
        range = 360.0f;   /* 上下限几乎重合的异常兜底 */

    if (g_door_height_cm > 0)
        deg_per_cm = range / (float)g_door_height_cm;
    else
        deg_per_cm = 1.0f;

    g_pos_slow_spd = -(float)g_slow_dn_spd;                 /* 关门缓行速度，负 */
    g_pos_slow_deg = (float)g_slow_dn_dist * deg_per_cm;

#if RUN_DEBUG
    printf("关门 目标=%ld.%u 缓行=%ld.%u\r\n",
           (long)g_pos_target, (u16)(g_pos_target * 10.0f) % 10,
           (long)g_pos_slow_deg, (u16)(g_pos_slow_deg * 10.0f) % 10);
#endif

    Wtn6170_PlayLang(VOICE_CLOSE_DOOR, VOICE_CLOSE_DOOR_EN); /* 关门语音 */

    Motor_RunToPos(-(float)g_run_spd, g_pos_target);
    OLED_ShowNum(104, 48, g_run_spd, 3, OLED_8X16);
    OLED_UpdateArea(104, 48, 24, 16);

    return STATE_RUNNING;
}

/* ---- 底部实时行（角度/速度） ---- */
static void Running_DrawBottom(void)
{
    OLED_ShowString(0, 48, (char *)(g_lang_cn ? "角度:" : "Angle:"), OLED_8X16);
    OLED_ShowString(70, 48, (char *)(g_lang_cn ? "速度:" : "Speed:"), OLED_8X16);
}

/* ---- 进入 Running：按模式画界面 ---- */
void Running_Entry(void)
{
    OLED_Clear();

    if (g_run_mode == RUN_MODE_OPEN)
    {
        OLED_ShowImage(0, 0, 16, 16, RunIcon);          /* 左上：两根竖条（运行中） */
        OLED_ShowString(96, 0, (char *)(g_lang_cn ? "运行" : "Run"), OLED_8X16);  /* 右上：运行 */
        OLED_ShowImage(48, 16, 32, 32, ArrowUpIcon);    /* 中间：大上箭头 */
    }
    else if (g_run_mode == RUN_MODE_CLOSE)
    {
        OLED_ShowImage(0, 0, 16, 16, RunIcon);          /* 左上：两根竖条（运行中） */
        OLED_ShowString(96, 0, (char *)(g_lang_cn ? "运行" : "Run"), OLED_8X16);  /* 右上：运行 */
        OLED_ShowImage(48, 16, 32, 32, ArrowDownIcon);  /* 中间：大下箭头 */
    }
    else /* RUN_MODE_STOP */
    {
        OLED_ShowImage(0, 0, 16, 16, StopIcon);         /* 左上：暂停三角（左竖右尖） */
        /* 右上角不显示汉字 */
        OLED_DrawRect(48, 16, 32, 32, OLED_FILLED);     /* 中间：大正方形 */
    }

    Running_DrawBottom();
		OLED_ShowFloatNum(32, 48, 0.0f, 3, 1, OLED_8X16);   /* 初始角度，后面由异步读刷新 */
    OLED_ShowNum(104, 48, g_run_spd, 3, OLED_8X16);     /* 当前设置速度 */
    OLED_UpdateArea(0, 0, 128, 64);
}

/* 返回键：第一次按 -> 切到停止界面（停留在 Running，不切回主界面）；
 *         停止界面再按一次 -> 回主界面 */
AppState_t Running_OnReturn(void)
{
    Motor_Stop();
    g_pos_run_act = 0;
    g_rev_pend    = 0;
    if (g_run_mode != RUN_MODE_STOP)
    {
        g_run_mode = RUN_MODE_STOP;
        Wtn6170_PlayLang(VOICE_STOP, VOICE_STOP_EN);   /* 停止语音 */
        Running_Entry();            /* 重画停止界面 */
        return STATE_RUNNING;
    }
    return STATE_WORK;              /* 再按一次停止：退出回主界面 */
}

/* 电机到位：开门/关门完成回主界面；停止界面忽略该事件 */
AppState_t Running_OnComplete(void)
{
    g_pos_run_act = 0;
    g_rev_pend    = 0;
    if (g_run_mode == RUN_MODE_STOP)
        return STATE_RUNNING;
    return STATE_WORK;
}

AppState_t Running_OnCameraObstacle(void)
{
    g_pos_run_act = 0;
    g_rev_pend    = 0;
    Motor_Stop();
    return STATE_WORK;
}

void Running_OnPosUpdate(float raw)
{
    float diff, move, vfd_pos, rem;
    u16 now, st;
    u8  raw_up;

    if (!g_pos_run_act)
        return;

    now = SysTick_GetTick();

    /* 每 500ms 打印一次 VFD 内部目标角，和 MCU 目标对比：卡停瞬间看这两个值是否一致 */
#if RUN_DEBUG
    if ((u16)(now - g_vfd_tgt_tick) >= 500)
    {
        g_vfd_tgt_tick = now;
        vfd_pos = Motor_GetVfdTargetPos();

        if (g_run_mode == RUN_MODE_OPEN)
            raw_up = g_motor_rev ? 0 : 1;
        else
            raw_up = g_motor_rev ? 1 : 0;

        rem = raw_up ? (g_pos_target - raw) : (raw - g_pos_target);
        if (rem < 0.0f)
            rem += 360.0f;

        if (vfd_pos < 0.0f)
            printf("VFD目标=FAIL MCU目标=%ld.%u 当前=%ld.%u 还差=%ld.%u\r\n",
                   (long)g_pos_target, (u16)(g_pos_target * 10.0f) % 10,
                   (long)raw, (u16)(raw * 10.0f) % 10,
                   (long)rem, (u16)(rem * 10.0f) % 10);
        else if (Motor_GetRunStatus(&st))
            printf("VFD目标=%ld.%u MCU目标=%ld.%u 当前=%ld.%u 还差=%ld.%u S=%04X\r\n",
                   (long)vfd_pos, (u16)(vfd_pos * 10.0f) % 10,
                   (long)g_pos_target, (u16)(g_pos_target * 10.0f) % 10,
                   (long)raw, (u16)(raw * 10.0f) % 10,
                   (long)rem, (u16)(rem * 10.0f) % 10,
                   (u16)st);
        else
            printf("VFD目标=%ld.%u MCU目标=%ld.%u 当前=%ld.%u 还差=%ld.%u S=FAIL\r\n",
                   (long)vfd_pos, (u16)(vfd_pos * 10.0f) % 10,
                   (long)g_pos_target, (u16)(g_pos_target * 10.0f) % 10,
                   (long)raw, (u16)(raw * 10.0f) % 10,
                   (long)rem, (u16)(rem * 10.0f) % 10);
    }
#endif

    /* 换向等待：停机后等门停稳，再按新方向起步 */
    if (g_rev_pend)
    {
        if (g_rev_last < 0.0f)
        {
            g_rev_last = raw;              /* 停机后第一拍只记录位置 */
        }
        else
        {
            float d = raw - g_rev_last;
            g_rev_last = raw;
            if (d < 0.0f) d = -d;
            if (d <= 0.05f)  g_rev_still++;
            else             g_rev_still = 0;
        }

        if (g_rev_still >= 2 || (u16)(now - g_rev_tick) >= 800)
        {
            u8 dir = g_rev_dir;
            printf("反向起步 停稳拍=%u 用时=%ums 当前=%ld.%u\r\n",
                   (u16)g_rev_still, (u16)(now - g_rev_tick),
                   (long)raw, (u16)(raw * 10.0f) % 10);
            g_rev_pend    = 0;
            g_pos_run_act = 0;             /* 允许重新起步 */
            if (dir == 1) Running_StartOpen();
            else          Running_StartClose();
        }
        return;
    }

    if ((u16)(now - g_pos_run_tick) >= RUN_POS_TIMEOUT_MS)
    {
#if RUN_DEBUG
        printf("超时 位置=%ld.%u 目标=%ld.%u\r\n",
               (long)raw, (u16)(raw * 10.0f) % 10,
               (long)g_pos_target, (u16)(g_pos_target * 10.0f) % 10);
#endif
        g_pos_run_act = 0;
        Motor_StopAt(g_pos_target);
        EnQueue(&event_queue, EVENT_RUN_COMPLETE);
        return;
    }

//    diff = raw - g_pos_target;
//    if (diff > 180.0f)      diff -= 360.0f;
//    else if (diff < -180.0f) diff += 360.0f;
//    if (diff < 0.0f)        diff = -diff;

//    move = raw - g_last_pos;
		diff = raw - g_pos_target;
    if (diff > 180.0f)      diff -= 360.0f;
    else if (diff < -180.0f) diff += 360.0f;
    if (diff < 0.0f)        diff = -diff;

    /* 缓行切换：按运行方向和安装方向算剩余角度 */
    if (!g_slow_switched)
    {
        float remaining;

        /* 1=本次运行会让角度读数增大；反向安装时开门角度反而减小 */
        if (g_run_mode == RUN_MODE_OPEN)
            raw_up = g_motor_rev ? 0 : 1;
        else
            raw_up = g_motor_rev ? 1 : 0;

        remaining = raw_up ? (g_pos_target - raw) : (raw - g_pos_target);
        if (remaining < 0.0f)
            remaining += 360.0f;

        if (remaining <= g_pos_slow_deg)
        {
#if RUN_DEBUG
            printf("切缓行 剩余=%ld.%u 缓行角=%ld.%u\r\n",
                   (long)remaining, (u16)(remaining * 10.0f) % 10,
                   (long)g_pos_slow_deg, (u16)(g_pos_slow_deg * 10.0f) % 10);
#endif
            g_slow_switched = 1;
            OLED_ShowNum(104, 48, (u16)((g_pos_slow_spd < 0.0f) ? -g_pos_slow_spd : g_pos_slow_spd), 3, OLED_8X16);
            OLED_UpdateArea(104, 48, 24, 16);
            Motor_UpdateTarget(g_pos_slow_spd, g_pos_target);
        }
    }

    move = raw - g_last_pos;
    if (move < 0.0f)        move = -move;
    g_last_pos = raw;

    if (diff <= RUN_POS_TOL_DEG)
    {
        if (move <= 0.05f)          /* 基本不走了 */
            g_pos_stable_cnt++;
        else
            g_pos_stable_cnt = 0;

        if (g_pos_stable_cnt >= 3)
        {
#if RUN_DEBUG
            printf("到位 位置=%ld.%u 目标=%ld.%u 差=%ld.%u 移动=%ld.%u 计数=%u\r\n",
                   (long)raw, (u16)(raw * 10.0f) % 10,
                   (long)g_pos_target, (u16)(g_pos_target * 10.0f) % 10,
                   (long)diff, (u16)(diff * 10.0f) % 10,
                   (long)move, (u16)(move * 10.0f) % 10,
                   (u16)g_pos_stable_cnt);
#endif
            g_pos_run_act = 0;
            Motor_StopAt(g_pos_target);
            EnQueue(&event_queue, EVENT_RUN_COMPLETE);
        }
    }
    else
    {
        g_pos_stable_cnt = 0;
    }


}


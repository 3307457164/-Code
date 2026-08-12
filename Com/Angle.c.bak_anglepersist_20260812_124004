/**
 * @file    Angle.c
 * @brief   连续角度处理 - VFD 原始位置(22.5 度周期锯齿) -> 0~360 度连续角度
 * @note    原始读数上电时可能落在任意 22.5 度窗口(0~22.5 / 90~112.5 / 157.5~180...),
 *          跨过 22.5 的整数倍(22.5/45/67.5/90/112.5...)即回零, 与上电位置无关。
 *          所以本模块只依赖相邻两拍的差值, 不做绝对读数假设:
 *          差值按 22.5 度取整得到跨过几个周期, 修正后累加成"连续展开位置";
 *          对连续位置做 5 拍中值滤波(剔除连续两拍内的尖刺/回摆、吸收读数抖动), 中值差分进 0~360 连续角;
 *          无效读数(NaN/越界)整拍丢弃。
 *          硬限制: 每拍真实运动必须小于半周期 11.25 度, 否则回零解算会方向二义。
 */

#include "Angle.h"
#include "SysTick.h"

/* ---- 参数 ---- */
#define POS_WRAP_DEG   22.5f          /* 回零周期 */
#define POS_RAW_MIN    (-20.0f)       /* 合法原始读数下限(宽容差) */
#define POS_RAW_MAX    (380.0f)       /* 合法原始读数上限(上电任意窗口+容差) */
#define POS_MAX_STEP   11.25f         /* 半周期, 单拍真实运动上限; corrected 数学上恒 <= 11.25, 此检查为保险 */
#define ANGLE_STEP_DEADBAND 1.0f  /* 输出迟滞：真实角度偏离当前显示值 >=1° 才 ±1 步进，把亚度抖动/单拍回摆挡在整数粒度外 */
#define ANGLE_DISP_MAX_SPEED 1.0f   /* 显示角度向真实角度逼近的最大速率 (°/s) */
#define ANGLE_DISP_MAX_DT_MS 1000   /* 显示更新最大拍间隔(ms)：超时后也不一步追平 */

/* ---- 连续角度状态 ---- */
static float g_angle;    /* 累计连续角度, 0~360 */
static float g_last;     /* 上一拍原始读数(任意窗口) */
static float g_cont;     /* 连续展开位置(跨回零已修正, 供中值滤波) */
static float g_cont_f[5];/* 最近 5 拍连续位置(中值滤波) */
static u8    g_cont_n;   /* 环形缓冲写位置 */
static float g_med_last; /* 上一次输出的中值(连续位置) */
static int16  g_out_int; /* 迟滞输出角度(整数度, 0~360) */
static u8    g_out_init; /* 输出基准已建立 */
static u8    g_init;     /* 是否已初始化 */
static float g_disp;      /* 显示角度(0~360, 限速追踪真实角度) */
static u16   g_disp_tick; /* 显示角度上次更新时刻 */
static u8    g_disp_init; /* 显示基准已建立 */

/**
 * @brief 初始化连续角度
 * @param raw_deg 当前 VFD 原始位置 (度, 任意窗口)
 * @note  上电调用一次; 角度从 0 开始累计; 连续位置也从 0 起
 */
void AngleInit(float raw_deg)
{
    g_angle    = 0.0f;
    g_last     = raw_deg;
    g_cont     = 0.0f;
    g_cont_f[0] = 0.0f;
    g_cont_f[1] = 0.0f;
    g_cont_f[2] = 0.0f;
    g_cont_f[3] = 0.0f;
    g_cont_f[4] = 0.0f;
    g_cont_n   = 0;
    g_med_last = 0.0f;
    g_out_int = 0;
    g_out_init = 0;
    g_init     = 1;
    g_disp      = 0.0f;
    g_disp_tick = 0;
    g_disp_init = 0;
}

/**
 * @brief 连续角度更新 (每拍调用一次)
 * @param raw_deg 当前 VFD 原始位置 (度)
 * @return 0~360 连续角度
 * @note  跨回零的差值正好是 22.5 的整数倍, round(delta/22.5) 解出周期数(向零截断);
 *        无效读数(NaN/越界)整拍丢弃; 抖动/回摆由 5 拍中值吸收, 输出带 ±1° 迟滞死区,
 *        显示永远按整数度步进、不来回蹭
 */
float AngleUpdate(float raw_deg)
{
    float delta, corrected, a, b, c, d, e, t, med;
    int16 n;

    if (!g_init)
    {
        AngleInit(raw_deg);
        return g_angle;
    }

    /* 无效读数: NaN 或越界, 整拍丢弃(不更新 g_last, 下一拍差值自动跨过这一拍) */
    if (raw_deg != raw_deg || raw_deg < POS_RAW_MIN || raw_deg > POS_RAW_MAX)
        return g_angle;

    delta = raw_deg - g_last;
    g_last = raw_deg;

    /* 跨回零修正: n = round(delta / 22.5), 与原始读数落在哪个窗口无关 */
    if (delta >= 0.0f)
        n = (int16)(delta / POS_WRAP_DEG + 0.5f);
    else
        n = (int16)(delta / POS_WRAP_DEG - 0.5f);
    corrected = delta - (float)n * POS_WRAP_DEG;

    /* 保险检查(正常不会触发): 修正步进的理论上限就是半周期 */
    if (corrected > POS_MAX_STEP || corrected < -POS_MAX_STEP)
        return g_angle;

    /* 连续展开位置推进 */
    g_cont += corrected;
    /* 5 拍中值滤波(对连续位置)：单拍尖刺和连续两拍的回摆/抖动都被中值吸收 */
    g_cont_f[g_cont_n % 5] = g_cont;
    g_cont_n++;
    if (g_cont_n < 5)
        return g_angle;

    a = g_cont_f[0]; b = g_cont_f[1]; c = g_cont_f[2]; d = g_cont_f[3]; e = g_cont_f[4];
    /* 5 元素排序网络(升序, 10 次比较) */
    if (a > b) { t = a; a = b; b = t; }
    if (b > c) { t = b; b = c; c = t; }
    if (c > d) { t = c; c = d; d = t; }
    if (d > e) { t = d; d = e; e = t; }
    if (a > b) { t = a; a = b; b = t; }
    if (b > c) { t = b; b = c; c = t; }
    if (c > d) { t = c; c = d; d = t; }
    if (a > b) { t = a; a = b; b = t; }
    if (b > c) { t = b; b = c; c = t; }
    if (a > b) { t = a; a = b; b = t; }
    med = c;

    if (g_cont_n == 5)   /* 首次凑满 5 拍: 只建立基准, 不累加 */
    {
        g_med_last = med;
        return g_angle;
    }

    g_angle += med - g_med_last;
    g_med_last = med;

    /* 归一化到 0~360 */
    while (g_angle >= 360.0f)
        g_angle -= 360.0f;
    while (g_angle < 0.0f)
        g_angle += 360.0f;

    /* 输出：整数度 + ±1° 迟滞死区。
     * VFD 位置带亚度抖动/单拍回摆(实测 ±0.1~2.9°)，连续值直接上屏会在整数边界来回蹭。
     * 真实角度偏离当前显示值 <1° 时不动，>=1° 才 ±1 步进：显示永远一度一度走、不回摆。 */
    if (!g_out_init)
    {
        g_out_int = (int16)(g_angle + 0.5f);
        g_out_init = 1;
    }
    else
    {
        float dev = g_angle - (float)g_out_int;
        if (dev > 180.0f)  dev -= 360.0f;
        else if (dev < -180.0f) dev += 360.0f;
        if (dev >= ANGLE_STEP_DEADBAND)
            g_out_int++;
        else if (dev <= -ANGLE_STEP_DEADBAND)
            g_out_int--;
        if (g_out_int < 0)   g_out_int = 360;   /* 0/360 回绕 */
        if (g_out_int > 360) g_out_int = 0;
    }
    return (float)g_out_int;
}

/**
 * @brief 显示角度初始化：显示基准 = 当前真实角度
 * @param real_deg 真实角度 (0~360, AngleUpdate 输出)
 * @note  AngleInit 已把 g_disp_init 清零，首次 AngleDisp_Update 也会懒初始化
 */
void AngleDisp_Init(float real_deg)
{
    g_disp      = real_deg;
    g_disp_tick = SysTick_GetTick();
    g_disp_init = 1;
}

/**
 * @brief 显示角度更新：向真实角度限速逼近（永不超过真实）
 * @param real_deg 真实角度 (0~360, AngleUpdate 输出)
 * @return 显示角度 (0~360, float)
 * @note  VFD 位置寄存器跳拍/回摆/冻结时，真实角度会大步跳；
 *        显示角度以 ANGLE_DISP_MAX_SPEED 限速平滑追过去，OLED 观感均匀。
 *        0/360 取最短路径；停机时显示追平真实后即停，不会超前。
 */
float AngleDisp_Update(float real_deg)
{
    float diff, max_step;
    u16 now, dt;

    if (!g_disp_init)
    {
        AngleDisp_Init(real_deg);
        return g_disp;
    }

    now = SysTick_GetTick();
    dt  = (u16)(now - g_disp_tick);
    g_disp_tick = now;
    if (dt > ANGLE_DISP_MAX_DT_MS)      /* 长时间没更新（读失败/超时）也不一步追平 */
        dt = ANGLE_DISP_MAX_DT_MS;
    max_step = ANGLE_DISP_MAX_SPEED * (float)dt / 1000.0f;

    diff = real_deg - g_disp;
    if (diff > 180.0f)       diff -= 360.0f;   /* 0/360 最短路径 */
    else if (diff < -180.0f) diff += 360.0f;
    if (diff > max_step)       diff = max_step;
    else if (diff < -max_step) diff = -max_step;
    g_disp += diff;

    while (g_disp >= 360.0f) g_disp -= 360.0f;
    while (g_disp < 0.0f)    g_disp += 360.0f;
    return g_disp;
}

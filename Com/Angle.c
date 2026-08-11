/**
 * @file    Angle.c
 * @brief   连续角度处理 - VFD 原始位置(22.5 度周期锯齿) -> 0~360 度连续角度
 * @note    原始读数上电时可能落在任意 22.5 度窗口(0~22.5 / 90~112.5 / 157.5~180...),
 *          跨过 22.5 的整数倍(22.5/45/67.5/90/112.5...)即回零, 与上电位置无关。
 *          所以本模块只依赖相邻两拍的差值, 不做绝对读数假设:
 *          差值按 22.5 度取整得到跨过几个周期, 修正后累加成"连续展开位置";
 *          对连续位置做 3 拍中值滤波(剔除单拍尖刺、吸收读数抖动), 中值差分进 0~360 连续角。
 *          无效读数(NaN/越界)整拍丢弃。
 *          硬限制: 每拍真实运动必须小于半周期 11.25 度, 否则回零解算会方向二义。
 */

#include "Angle.h"

/* ---- 参数 ---- */
#define POS_WRAP_DEG   22.5f          /* 回零周期 */
#define POS_RAW_MIN    (-20.0f)       /* 合法原始读数下限(宽容差) */
#define POS_RAW_MAX    (380.0f)       /* 合法原始读数上限(上电任意窗口+容差) */
#define POS_MAX_STEP   11.25f         /* 半周期, 单拍真实运动上限; corrected 数学上恒 <= 11.25, 此检查为保险 */

/* ---- 连续角度状态 ---- */
static float g_angle;    /* 累计连续角度, 0~360 */
static float g_last;     /* 上一拍原始读数(任意窗口) */
static float g_cont;     /* 连续展开位置(跨回零已修正, 供中值滤波) */
static float g_cont_f[3];/* 最近 3 拍连续位置(中值滤波) */
static u8    g_cont_n;   /* 环形缓冲写位置 */
static float g_med_last; /* 上一次输出的中值(连续位置) */
static u8    g_init;     /* 是否已初始化 */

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
    g_cont_n   = 0;
    g_med_last = 0.0f;
    g_init     = 1;
}

/**
 * @brief 连续角度更新 (每拍调用一次)
 * @param raw_deg 当前 VFD 原始位置 (度)
 * @return 0~360 连续角度
 * @note  跨回零的差值正好是 22.5 的整数倍, round(delta/22.5) 解出周期数(向零截断);
 *        无效读数(NaN/越界)整拍丢弃; 抖动/单拍尖刺由 3 拍中值吸收,
 *        不做死区滤波: 死区丢拍会带来累计丢量, 中值本身就能过滤抖动
 */
float AngleUpdate(float raw_deg)
{
    float delta, corrected, a, b, c, med;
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

    /* 3 拍中值滤波(对连续位置, 抖动被中值吸收, 不会产生虚假漂移) */
    g_cont_f[g_cont_n % 3] = g_cont;
    g_cont_n++;
    if (g_cont_n < 3)
        return g_angle;

    a = g_cont_f[0]; b = g_cont_f[1]; c = g_cont_f[2];
    if (a > b) { float t = a; a = b; b = t; }
    if (b > c) { float t = b; b = c; c = t; }
    if (a > b) { float t = a; a = b; b = t; }
    med = b;

    if (g_cont_n == 3)   /* 首次凑满 3 拍: 只建立基准, 不累加 */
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

    return g_angle;
}
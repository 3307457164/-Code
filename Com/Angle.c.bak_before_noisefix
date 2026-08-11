/**
 * @file    Angle.c
 * @brief   连续角度处理 - VFD 原始位置(每 22.5° 回零) -> 0~360° 连续角度
 * @note    核心: 每拍 delta = 当前原始 - 上一拍原始,
 *          n = round(delta / POS_PERIOD) 识别跨过几个回零周期,
 *          corrected = delta - n * POS_PERIOD 后再累加, 最后归一化到 0~360
 */

#include "Angle.h"

/* ---- 连续角度状态 ---- */
static float g_angle;   /* 累计连续角度, 0~360 */
static float g_last;    /* 上一拍原始读数 */
static u8    g_init;    /* 是否已初始化 */

/**
 * @brief 初始化连续角度
 * @param raw_deg 当前 VFD 原始位置 (度)
 * @note  上电调用一次; 角度从 0 开始累计
 */
void AngleInit(float raw_deg)
{
    g_angle = 0.0f;
    g_last  = raw_deg;
    g_init  = 1;
}

/**
 * @brief 连续角度更新 (每拍调用一次)
 * @param raw_deg 当前 VFD 原始位置 (度)
 * @return 0~360 连续角度
 */
float AngleUpdate(float raw_deg)
{
    float delta, corrected;
    int16 n;

    if (!g_init)
    {
        AngleInit(raw_deg);
        return g_angle;
    }

    delta = raw_deg - g_last;
    g_last = raw_deg;

    /* 回零修正: n = round(delta / POS_PERIOD), 正反转自动识别 */
    if (delta >= 0.0f)
        n = (int16)(delta / POS_PERIOD + 0.5f);
    else
        n = (int16)(delta / POS_PERIOD - 0.5f);

    corrected = delta - (float)n * POS_PERIOD;

    g_angle += corrected;

    /* 归一化到 0~360 */
    while (g_angle >= 360.0f)
        g_angle -= 360.0f;
    while (g_angle < 0.0f)
        g_angle += 360.0f;

    return g_angle;
}

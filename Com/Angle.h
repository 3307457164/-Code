/**
 * @file    Angle.h
 * @brief   连续角度处理 - VFD 原始位置(每 22.5° 回零) -> 0~360° 连续角度
 * @note    用法: 上电 AngleInit(raw); 之后每拍读到原始位置喂 AngleUpdate(raw),
 *          返回值为 0~360 连续角度, 跨 22.5° 回零自动修正
 */
#ifndef __ANGLE_H
#define __ANGLE_H

#include "Type_def.h"

/* VFD 位置回零周期 (实测 256 计数 = 22.5°) */
#define POS_PERIOD  22.5f

/* ---- 角度接口 ---- */
void  AngleInit(float raw_deg);    /* 初始化: 记录当前原始读数, 角度从 0 开始累计 */
float AngleUpdate(float raw_deg);  /* 更新: 喂一拍原始读数, 返回 0~360 连续角度 */

/* ---- 显示角度（假显示层）: 向真实角度限速追踪, OLED 用这个 ---- */
void  AngleDisp_Init(float real_deg);                  /* 显示基准 = 当前真实角度 */
float AngleDisp_Update(float real_deg);                /* 每拍调用, 返回显示角度 (0~360) */

#endif

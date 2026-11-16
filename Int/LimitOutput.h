/**
 * @file    LimitOutput.h
 * @brief   上下限位到位输出接口
 */

#ifndef __LIMIT_OUTPUT_H
#define __LIMIT_OUTPUT_H

#include "Type_def.h"

/**
 * @brief 初始化上下限位输出引脚
 * @note  P2.3=上限位到位，P2.2=下限位到位，推挽输出，默认低电平
 */
void LimitOutput_Init(void);

/**
 * @brief 更新上下限位到位输出
 * @param upper_active 1=上限位到位
 * @param lower_active 1=下限位到位
 */
void LimitOutput_Update(u8 upper_active, u8 lower_active);

void LimitOutput_GetState(u8 *upper_active, u8 *lower_active);

#endif

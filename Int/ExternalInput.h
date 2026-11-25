/**
 * @file    ExternalInput.h
 * @brief   外部隔离输入接口
 */

#ifndef __EXTERNAL_INPUT_H
#define __EXTERNAL_INPUT_H

#include "Type_def.h"

/**
 * @brief  初始化三路高有效外部输入
 * @note   P2.0、P3.6、P3.7 配置为高阻数字输入，不开启内部上拉。
 */
void ExternalInput_Init(void);

/**
 * @brief  1ms 采样并执行统一防抖
 * @note   由 Timer3 中断调用。
 */
void ExternalInput_Poll1ms(void);

/**
 * @brief  取走一次外部触发请求
 * @return 1=有触发，0=无触发
 */
u8 ExternalInput_TakeTrigger(void);

#endif

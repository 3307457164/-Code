/**
 * @file    EmergencyStop.h
 * @brief   紧急停止输入与锁存接口。
 *
 * P1.3 为低电平有效的急停输入，按下后锁存，必须由本地确认键解除。
 */

#ifndef __EMERGENCY_STOP_H
#define __EMERGENCY_STOP_H

#include "Type_def.h"

/**
 * @brief  初始化 P1.3 急停输入。
 *
 * @note   P1.3 配置为高阻输入并开启内部上拉，低电平表示急停触发。
 * @note   上电时如果输入已经为低电平，会立即锁存急停状态。
 */
void EmergencyStop_Init(void);

/**
 * @brief  在 1ms 定时器中断中采样急停输入。
 *
 * @note   只要检测到低电平就锁存，不依赖外部中断。
 */
void EmergencyStop_Poll1ms(void);

/**
 * @brief  查询急停是否已经锁存。
 *
 * @return 1=急停已锁存，0=未锁存
 */
u8 EmergencyStop_IsLatched(void);

/**
 * @brief  查询急停输入当前是否为低电平。
 *
 * @return 1=急停输入有效，0=急停输入无效
 */
u8 EmergencyStop_IsInputActive(void);

/**
 * @brief  查询本地确认键是否被物理按下。
 *
 * @return 1=确认键按下，0=确认键未按下
 */
u8 EmergencyStop_IsConfirmHeld(void);

/**
 * @brief  清除急停锁存。
 *
 * @note   只能在本机确认急停输入已释放且本地确认键长按完成后调用。
 */
void EmergencyStop_ClearLatch(void);

#endif

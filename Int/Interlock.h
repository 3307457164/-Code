/**
 * @file    Interlock.h
 * @brief   双门互锁输入输出接口
 */

#ifndef __INTERLOCK_H
#define __INTERLOCK_H

#include "Type_def.h"

/**
 * @brief  初始化互锁输入输出
 *
 * @note   P3.4 为互锁输出；MCU 输出高电平时互锁端子输出低电平。
 * @note   P3.5 为互锁输入；MCU 输入高电平表示对方互锁有效。
 * @note   上电默认保持互锁有效，门完全关闭后才释放。
 */
void Interlock_Init(void);

/**
 * @brief  根据门是否完全关闭更新互锁输出
 *
 * @param  door_closed 1=门完全关闭，0=门未完全关闭
 */
void Interlock_Update(u8 door_closed);

/**
 * @brief  设置互锁功能开启或关闭
 *
 * @param  enabled 1=开启，0=关闭
 * @note   关闭时释放 P3.4，并忽略 P3.5 输入。
 */
void Interlock_SetEnabled(u8 enabled);

/**
 * @brief  查询互锁功能是否开启
 *
 * @return 1=开启，0=关闭
 */
u8 Interlock_GetEnabled(void);

/**
 * @brief  判断当前是否允许开门
 *
 * @return 1=允许开门，0=对方互锁有效，禁止开门
 */
u8 Interlock_CanOpen(void);

#endif

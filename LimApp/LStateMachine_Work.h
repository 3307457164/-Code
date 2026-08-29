#ifndef __LSTATE_MACHINE_WORK_H
#define __LSTATE_MACHINE_WORK_H

#include "LStateMachine.h"

/**
 * @brief 进入限位 Work 主界面
 */
void LWork_Entry(void);

/**
 * @brief Work 态心跳，处理警告倒计时
 */
void LWork_Tick(void);

/**
 * @brief Work 态上键处理
 */
LSM_State_t LWork_OnUp(void);

/**
 * @brief Work 态下键处理
 */
LSM_State_t LWork_OnDown(void);

/**
 * @brief 长按确认进入设置
 */
LSM_State_t LWork_OnConfirmLong(void);

#endif

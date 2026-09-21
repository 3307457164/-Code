#ifndef __LOGIC_H
#define __LOGIC_H

#include "StateMachine.h"
#include "StateMachine_Work.h"
#include "StateMachine_Setup.h"
#include "StateMachine_Learn.h"
#include "LStateMachine.h"
#include "Motor.h"
#include "SysTick.h"
#include "Param.h"

/**
 * @brief 根据当前控制模式初始化对应 App
 */
void Logic_Init(void);

/**
 * @brief 运行当前控制模式对应的 App 逻辑
 */
void Logic_Run(void);

/**
 * @brief  判断当前是否处于 Work 状态
 *
 * @return 1=Work，0=其他状态
 */
u8 Logic_IsWork(void);

/**
 * @brief  判断当前是否处于 Running 状态
 *
 * @return 1=Running，0=其他状态
 */
u8 Logic_IsRunning(void);

#endif
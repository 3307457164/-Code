#ifndef __LOGIC_H
#define __LOGIC_H

#include "StateMachine.h"
#include "StateMachine_Work.h"
#include "StateMachine_Setup.h"
#include "StateMachine_Learn.h"
#include "StateMachine_Running.h"
#include "LStateMachine.h"
#include "LStateMachine_Running.h"
#include "Motor.h"
#include "SysTick.h"
#include "Param.h"

#define LOGIC_STATE_WORK        0
#define LOGIC_STATE_RUNNING     1
#define LOGIC_STATE_SETUP       2
#define LOGIC_STATE_LEARN       3
#define LOGIC_STATE_JOG         4
#define LOGIC_STATE_MEMORY      5
#define LOGIC_STATE_ESTOP       6
#define LOGIC_STATE_UNKNOWN     7

typedef struct
{
    u8 mode;
    u8 state;
    u8 emergency;
    u8 direction;
    u8 position_valid;
    float position;
    u8 upper_limit;
    u8 lower_limit;
} Logic_StatusSnapshot_t;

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

void Logic_GetStatusSnapshot(Logic_StatusSnapshot_t *snapshot);
u8 Logic_TakeCloudResult(void);

#endif
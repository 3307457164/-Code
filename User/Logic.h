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

/**
 * @brief 应用层只读状态快照
 */
typedef struct
{
    u8 mode;            /* CONTROL_ENCODER 或 CONTROL_LIMIT */
    u8 state;           /* LOGIC_STATE_xxx */
    u8 emergency;       /* 1=急停已锁存 */
    u8 license_locked;  /* 1=许可锁定 */
    u8 direction;       /* 1=开门，2=关门，0=停止 */
    u8 position_valid;  /* 1=position 有效 */
    u16 position_x10;   /* 门体开度百分比 x10，0~1000 */
    u8 speed_hz;        /* 当前运行频率 Hz，停止时为 0 */
    u8 upper_limit;     /* 1=上限位到位 */
    u8 lower_limit;     /* 1=下限位到位 */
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

/**
 * @brief 判断当前是否可启动或切换到指定方向
 * @param dir 1=开门 2=关门
 */
u8 Logic_CanStartDirection(u8 dir);

/**
 * @brief  获取当前应用状态快照
 * @param  snapshot 输出快照，不能为空
 * @note   本函数只读取状态，不会触发任何动作。
 */
void Logic_GetStatusSnapshot(Logic_StatusSnapshot_t *snapshot);

/**
 * @brief  取走一次云端命令执行结果
 * @return CLOUD_RESULT_NONE/OK/REJECT
 */
u8 Logic_TakeCloudResult(void);

#endif

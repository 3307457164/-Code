#ifndef __LSTATE_MACHINE_H
#define __LSTATE_MACHINE_H

#include "StateMachine.h"

/**
 * @brief 限位开关模式状态枚举
 */
typedef enum {
    LSM_STATE_WORK  = 0,   /* 工作主界面 */
    LSM_STATE_SETUP = 1,   /* 设置界面 */
    LSM_STATE_LEARN = 2,   /* 遥控配对 */
    LSM_STATE_RUNNING = 3, /* 开门/关门运行 */
    LSM_STATE_MEMORY  = 4, /* 机械行程标定 */
    LSM_STATE_JOG     = 5, /* 电机点动 */
} LSM_State_t;

/**
 * @brief 限位模式事件，复用编码器同一套应用事件
 */
typedef AppEvent_t LSM_Event_t;

/**
 * @brief 状态动作函数指针
 */
typedef LSM_State_t (*LSM_Action)(void);

/**
 * @brief 状态转移表项
 */
typedef struct {
    LSM_State_t  cur_state;   /* 当前状态 */
    LSM_Event_t  event;       /* 触发事件 */
    LSM_Action   action;      /* 动作函数 */
} LSM_TransItem_t;

void LSM_Init(void);
void LSM_Run(void);
void LSM_Tick(void);
LSM_State_t LSM_GetState(void);

/**
 * @brief  取走限位模式状态机最近一次云端命令结果
 */
u8 LSM_TakeCloudResult(void);
#endif

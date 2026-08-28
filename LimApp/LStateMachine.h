#ifndef __LSTATE_MACHINE_H
#define __LSTATE_MACHINE_H

#include "StateMachine.h"   /* AppEvent_t / event_queue */

/**
 * @brief 限位开关模式状态枚举
 */
typedef enum {
    L_STATE_WORK  = 0,
    L_STATE_WARN  = 1,
    L_STATE_SETUP = 2,
} L_State_t;

/**
 * @brief 限位模式事件，复用编码器同一套应用事件
 */
typedef AppEvent_t L_Event_t;

/**
 * @brief 状态动作函数指针
 */
typedef L_State_t (*L_Action)(void);

/**
 * @brief 状态转移表项
 */
typedef struct {
    L_State_t  cur_state;
    L_Event_t  event;
    L_Action   action;
} L_TransItem_t;

#endif
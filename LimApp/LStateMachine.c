#include "LStateMachine.h"
#include "Debug.h"
#include "LStateMachine_Work.h"
#include "LStateMachine_Setup.h"
#include "LStateMachine_Learn.h"
#include "LStateMachine_Running.h"
#include "LStateMachine_Memory.h"
#include <stdio.h>

static LSM_State_t g_state = LSM_STATE_WORK;

/**
 * @brief 限位状态枚举转中文名（日志用）
 */
static const char *LSM_StateName(u8 s)
{
    switch (s)
    {
    case LSM_STATE_WORK:    return "工作";
    case LSM_STATE_SETUP:   return "设置";
    case LSM_STATE_LEARN:   return "遥控配对";
    case LSM_STATE_RUNNING: return "运行中";
    case LSM_STATE_MEMORY:  return "缓行记忆";
    default:                return "未知状态";
    }
}

/**
 * @brief 应用事件转中文名（日志用）
 */
static const char *LSM_EventName(u8 e)
{
    switch (e)
    {
    case EVENT_KEY_UP:          return "上键";
    case EVENT_KEY_DOWN:        return "下键";
    case EVENT_KEY_RETURN:      return "返回键";
    case EVENT_KEY_CONFIRM:     return "确认键";
    case EVENT_CONFIRM_LONG:    return "确认长按";
    case EVENT_KEY_UP_PRESS:    return "上键按下";
    case EVENT_KEY_DOWN_PRESS:  return "下键按下";
    case EVENT_KEY_UP_LONG:     return "上键长按";
    case EVENT_KEY_UP_RELEASE:  return "上键松开";
    case EVENT_KEY_DOWN_RELEASE: return "下键松开";
    case EVENT_KEY_DOWN_LONG:   return "下键长按";
    case EVENT_RUN_COMPLETE:    return "运行完成";
    default:                    return "其它事件";
    }
}

const LSM_TransItem_t code g_lsm_trans[] = {
    {LSM_STATE_WORK,  EVENT_KEY_UP,          LWork_OnUp},
    {LSM_STATE_WORK,  EVENT_KEY_DOWN,        LWork_OnDown},
    {LSM_STATE_WORK,  EVENT_CONFIRM_LONG,    LWork_OnConfirmLong},

    {LSM_STATE_SETUP, EVENT_KEY_UP,          LSetup_OnKeyUp},
    {LSM_STATE_SETUP, EVENT_KEY_DOWN,        LSetup_OnKeyDown},
    {LSM_STATE_SETUP, EVENT_KEY_UP_LONG,     LSetup_OnKeyUpLong},
    {LSM_STATE_SETUP, EVENT_KEY_DOWN_LONG,   LSetup_OnKeyDownLong},
    {LSM_STATE_SETUP, EVENT_KEY_UP_PRESS,    LSetup_OnKeyUpPress},
    {LSM_STATE_SETUP, EVENT_KEY_DOWN_PRESS,  LSetup_OnKeyDownPress},
    {LSM_STATE_SETUP, EVENT_KEY_CONFIRM,     LSetup_OnConfirm},
    {LSM_STATE_SETUP, EVENT_CONFIRM_LONG,    LSetup_OnConfirmLong},
    {LSM_STATE_SETUP, EVENT_KEY_RETURN,      LSetup_OnBack},

    {LSM_STATE_LEARN, EVENT_KEY_UP,          LLearn_OnKeyUp},
    {LSM_STATE_LEARN, EVENT_KEY_DOWN,        LLearn_OnKeyDown},
    {LSM_STATE_LEARN, EVENT_KEY_CONFIRM,     LLearn_OnConfirm},
    {LSM_STATE_LEARN, EVENT_CONFIRM_LONG,    LLearn_OnConfirmLong},
    {LSM_STATE_LEARN, EVENT_KEY_RETURN,      LLearn_OnBack},

    {LSM_STATE_RUNNING, EVENT_KEY_UP,         LRunning_ResumeOpen},
    {LSM_STATE_RUNNING, EVENT_KEY_DOWN,       LRunning_ResumeClose},
    {LSM_STATE_RUNNING, EVENT_KEY_RETURN,     LRunning_OnReturn},
    {LSM_STATE_RUNNING, EVENT_RUN_COMPLETE,   LRunning_OnComplete},

    {LSM_STATE_MEMORY, EVENT_KEY_UP,          LMemory_OnKeyUp},
    {LSM_STATE_MEMORY, EVENT_KEY_DOWN,        LMemory_OnKeyDown},
    {LSM_STATE_MEMORY, EVENT_KEY_CONFIRM,     LMemory_OnConfirm},
    {LSM_STATE_MEMORY, EVENT_KEY_RETURN,      LMemory_OnReturn},
    {LSM_STATE_MEMORY, EVENT_RUN_COMPLETE,    LMemory_OnComplete},
};

#define LSM_TRANS_SIZE (sizeof(g_lsm_trans) / sizeof(g_lsm_trans[0]))

typedef void (*LSM_Entry)(void);
const LSM_Entry code g_lsm_entry[] = {
    LWork_Entry,
    LSetup_Entry,
    LLearn_Entry,
    LRunning_Entry,
    LMemory_Entry,
};

typedef void (*LSM_TickFn)(void);
const LSM_TickFn code g_lsm_tick[] = {
    LWork_Tick,
    LSetup_Tick,
    LLearn_Tick,
    LRunning_Tick,
    LMemory_Tick,
};

void LSM_Init(void)
{
    g_state = LSM_STATE_WORK;
    g_lsm_entry[g_state]();
}

void LSM_Run(void)
{
    AppEvent_t event;
    u8 i;

    if (!Dequeue(&event_queue, (u8 *)&event))
        return;
    if (event == EVENT_NONE)
        return;

    for (i = 0; i < LSM_TRANS_SIZE; i++)
    {
        if (g_lsm_trans[i].cur_state == g_state &&
            g_lsm_trans[i].event == event)
        {
            LSM_State_t new_state = g_lsm_trans[i].action();

            APP_LOG(printf("限位状态 %s -> %s (事件:%s)\r\n",
                   LSM_StateName(g_state), LSM_StateName(new_state),
                   LSM_EventName(event)));
            if (new_state != g_state)
            {
                g_state = new_state;
                g_lsm_entry[g_state]();
            }
            return;
        }
    }
}

void LSM_Tick(void)
{
    g_lsm_tick[g_state]();
}

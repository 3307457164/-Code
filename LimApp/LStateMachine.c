#include "LStateMachine.h"
#include "Debug.h"
#include "LStateMachine_Work.h"
#include "LStateMachine_Setup.h"
#include "LStateMachine_Learn.h"
#include "LStateMachine_Running.h"
#include "LStateMachine_Memory.h"
#include "LStateMachine_Jog.h"
#include "Motor.h"
#include "SysTick.h"
#include "LimitOutput.h"
#include <stdio.h>

static LSM_State_t g_state = LSM_STATE_WORK;
static u16 g_limit_out_tick;
static u8  g_limit_out_pending;
static u8  s_cloud_result;

#if APP_LOG_ENABLE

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
    case LSM_STATE_MEMORY:  return "行程标定";
    case LSM_STATE_JOG:     return "电机点动";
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
    case EVENT_UP:           return "上键";
    case EVENT_DOWN:         return "下键";
    case EVENT_BACK:         return "返回键";
    case EVENT_CONFIRM:      return "确认键";
    case EVENT_CONFIRM_LONG: return "确认长按";
    case EVENT_UP_PRESS:     return "上键按下";
    case EVENT_DOWN_PRESS:   return "下键按下";
    case EVENT_UP_LONG:      return "上键长按";
    case EVENT_UP_RELEASE:   return "上键松开";
    case EVENT_DOWN_RELEASE: return "下键松开";
    case EVENT_DOWN_LONG:    return "下键长按";
    case EVENT_RUN_COMPLETE:    return "运行完成";
    default:                    return "其它事件";
    }
}

#endif

const LSM_TransItem_t code g_lsm_trans[] = {
    {LSM_STATE_WORK,  EVENT_UP,          LWork_OnUp},
    {LSM_STATE_WORK,  EVENT_DOWN,        LWork_OnDown},
    {LSM_STATE_WORK,  EVENT_UP_PRESS,    LWork_OnUp},
    {LSM_STATE_WORK,  EVENT_DOWN_PRESS,  LWork_OnDown},
    {LSM_STATE_WORK,  EVENT_CONFIRM_LONG,    LWork_OnConfirmLong},
    {LSM_STATE_WORK,  EVENT_CLOUD_OPEN,  LWork_OnUp},
    {LSM_STATE_WORK,  EVENT_CLOUD_CLOSE, LWork_OnDown},

    {LSM_STATE_SETUP, EVENT_UP,          LSetup_OnKeyUp},
    {LSM_STATE_SETUP, EVENT_DOWN,        LSetup_OnKeyDown},
    {LSM_STATE_SETUP, EVENT_UP_LONG,     LSetup_OnKeyUpLong},
    {LSM_STATE_SETUP, EVENT_DOWN_LONG,   LSetup_OnKeyDownLong},
    {LSM_STATE_SETUP, EVENT_UP_PRESS,    LSetup_OnKeyUpPress},
    {LSM_STATE_SETUP, EVENT_DOWN_PRESS,  LSetup_OnKeyDownPress},
    {LSM_STATE_SETUP, EVENT_CONFIRM,     LSetup_OnConfirm},
    {LSM_STATE_SETUP, EVENT_CONFIRM_LONG,    LSetup_OnConfirmLong},
    {LSM_STATE_SETUP, EVENT_BACK,      LSetup_OnBack},

    {LSM_STATE_LEARN, EVENT_UP,          LLearn_OnKeyUp},
    {LSM_STATE_LEARN, EVENT_DOWN,        LLearn_OnKeyDown},
    {LSM_STATE_LEARN, EVENT_CONFIRM,     LLearn_OnConfirm},
    {LSM_STATE_LEARN, EVENT_CONFIRM_LONG,    LLearn_OnConfirmLong},
    {LSM_STATE_LEARN, EVENT_BACK,      LLearn_OnBack},

    {LSM_STATE_RUNNING, EVENT_UP,         LRunning_ResumeOpen},
    {LSM_STATE_RUNNING, EVENT_DOWN,       LRunning_ResumeClose},
    {LSM_STATE_RUNNING, EVENT_UP_PRESS,   LRunning_ResumeOpen},
    {LSM_STATE_RUNNING, EVENT_DOWN_PRESS, LRunning_ResumeClose},
    {LSM_STATE_RUNNING, EVENT_BACK,     LRunning_OnReturn},
    {LSM_STATE_RUNNING, EVENT_RUN_COMPLETE,   LRunning_OnComplete},
    {LSM_STATE_RUNNING, EVENT_CLOUD_STOP, LRunning_OnCloudStop},
    {LSM_STATE_RUNNING, EVENT_CLOUD_OPEN,  LRunning_ResumeOpen},
    {LSM_STATE_RUNNING, EVENT_CLOUD_CLOSE, LRunning_ResumeClose},

    {LSM_STATE_MEMORY, EVENT_UP,          LMemory_OnKeyUp},
    {LSM_STATE_MEMORY, EVENT_DOWN,        LMemory_OnKeyDown},
    {LSM_STATE_MEMORY, EVENT_CONFIRM,     LMemory_OnConfirm},
    {LSM_STATE_MEMORY, EVENT_BACK,      LMemory_OnReturn},
    {LSM_STATE_MEMORY, EVENT_RUN_COMPLETE,    LMemory_OnComplete},

    {LSM_STATE_JOG, EVENT_UP_PRESS,      LJog_OnUpPress},
    {LSM_STATE_JOG, EVENT_DOWN_PRESS,    LJog_OnDownPress},
    {LSM_STATE_JOG, EVENT_UP_RELEASE,    LJog_OnUpRelease},
    {LSM_STATE_JOG, EVENT_DOWN_RELEASE,  LJog_OnDownRelease},
    {LSM_STATE_JOG, EVENT_BACK,          LJog_OnReturn},
};

#define LSM_TRANS_SIZE (sizeof(g_lsm_trans) / sizeof(g_lsm_trans[0]))

typedef void (*LSM_Entry)(void);
const LSM_Entry code g_lsm_entry[] = {
    LWork_Entry,
    LSetup_Entry,
    LLearn_Entry,
    LRunning_Entry,
    LMemory_Entry,
    LJog_Entry,
};

typedef void (*LSM_TickFn)(void);
const LSM_TickFn code g_lsm_tick[] = {
    LWork_Tick,
    LSetup_Tick,
    LLearn_Tick,
    LRunning_Tick,
    LMemory_Tick,
    LJog_Tick,
};

void LSM_Init(void)
{
    g_state = LSM_STATE_WORK;
    g_limit_out_tick = SysTick_GetTick();
    g_limit_out_pending = 0;
    s_cloud_result = CLOUD_RESULT_NONE;
    g_lsm_entry[g_state]();
}

static void LSM_PollIdleLimitOutput(void)
{
    u16 st;
    u16 now;

    if (Motor_AsyncPollStatus(&st))
    {
        g_limit_out_pending = 0;
        LimitOutput_Update(LSM_UP_LIMIT_ACTIVE(st), LSM_DN_LIMIT_ACTIVE(st));
        LRunning_ObserveLimits(0,
                               LSM_UP_LIMIT_ACTIVE(st),
                               LSM_DN_LIMIT_ACTIVE(st));
    }
    else if (g_limit_out_pending && !Motor_AsyncBusy())
    {
        g_limit_out_pending = 0;
    }

    now = SysTick_GetTick();
    if (!g_limit_out_pending && !Motor_AsyncBusy() &&
        (u16)(now - g_limit_out_tick) >= 100u)
    {
        g_limit_out_tick = now;
        g_limit_out_pending = Motor_AsyncReadStatus();
    }
}
/**
 * @brief  获取限位模式当前状态
 *
 * @return 当前状态
 */
LSM_State_t LSM_GetState(void)
{
    return g_state;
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

            if (event == EVENT_CLOUD_OPEN || event == EVENT_CLOUD_CLOSE)
                s_cloud_result = (new_state == LSM_STATE_RUNNING) ?
                                 CLOUD_RESULT_OK : CLOUD_RESULT_REJECT;
            else if (event == EVENT_CLOUD_STOP)
            {
                s_cloud_result = (new_state == LSM_STATE_WORK) ?
                                 CLOUD_RESULT_OK : CLOUD_RESULT_REJECT;
            }

            if (new_state != g_state)
            {
                g_state = new_state;
                g_lsm_entry[g_state]();
            }
            return;
        }
    }

    if (event == EVENT_CLOUD_OPEN ||
        event == EVENT_CLOUD_CLOSE ||
        event == EVENT_CLOUD_STOP)
    {
        s_cloud_result = CLOUD_RESULT_REJECT;
    }
}

u8 LSM_TakeCloudResult(void)
{
    u8 result = s_cloud_result;
    s_cloud_result = CLOUD_RESULT_NONE;
    return result;
}

void LSM_Tick(void)
{
    if (g_state != LSM_STATE_JOG &&
        g_state != LSM_STATE_RUNNING &&
        g_state != LSM_STATE_MEMORY)
    {
        LSM_PollIdleLimitOutput();
    }

    g_lsm_tick[g_state]();
}

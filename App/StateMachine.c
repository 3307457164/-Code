#include "StateMachine.h"
#include "StateMachine_Work.h"
#include "StateMachine_Setup.h"
#include "StateMachine_Running.h"
#include "StateMachine_Learn.h"

/* ── 全局当前状态 ── */
static AppState_t g_cur_state;

/* ── 转换表 ── */
const TransItem_t g_trans_table[] = {
    /* ──── Work 态 ──── */
    {STATE_WORK,    EVENT_KEY_UP,        Work_OnKeyUp},
    {STATE_WORK,    EVENT_KEY_DOWN,      Work_OnKeyDown},
    {STATE_WORK,    EVENT_KEY_STOP,      Work_OnStop},
    {STATE_WORK,    EVENT_KEY_LOCK,      Work_OnLock},
    {STATE_WORK,    EVENT_PASSWORD_OK,   Work_OnPwdOk},

    /* ──── Running 态 ──── */
    {STATE_RUNNING, EVENT_KEY_STOP,      Running_OnStop},
    {STATE_RUNNING, EVENT_RUN_COMPLETE,  Running_OnComplete},

    /* ──── Setup 态 ──── */
    {STATE_SETUP,   EVENT_KEY_UP,        Setup_OnKeyUp},
    {STATE_SETUP,   EVENT_KEY_DOWN,      Setup_OnKeyDown},
    {STATE_SETUP,   EVENT_KEY_STOP,      Setup_OnConfirm},
    {STATE_SETUP,   EVENT_KEY_LOCK,      Setup_OnBack},

    /* ──── Learn 态 ──── */
    {STATE_LEARN,   EVENT_KEY_STOP,      Learn_OnConfirm},
    {STATE_LEARN,   EVENT_KEY_LOCK,      Learn_OnBack},
};

#define TRANS_TABLE_SIZE  (sizeof(g_trans_table) / sizeof(g_trans_table[0]))

/* ── 初始化 ── */
void SM_Init(void)
{
    g_cur_state = STATE_WORK;
}

/* ── 调度引擎 ── */
void SM_Run(AppEvent_t event)
{
    u8 i;

    for (i = 0; i < TRANS_TABLE_SIZE; i++)
    {
        if (g_trans_table[i].cur_state == g_cur_state && g_trans_table[i].event == event)
        {
            g_cur_state = g_trans_table[i].action();
            return;
        }
    }
}
#include "StateMachine_Work.h"

AppState_t Work_OnKeyUp(void)
{
    return STATE_RUNNING;
}

AppState_t Work_OnKeyDown(void)
{
    return STATE_RUNNING;
}

AppState_t Work_OnStop(void)
{
    return STATE_WORK;
}

AppState_t Work_OnLock(void)
{
    /* TODO: 弹出密码输入界面，密码对了抛 EVENT_PASSWORD_OK */
    return STATE_WORK;
}

AppState_t Work_OnPwdOk(void)
{
    return STATE_SETUP;
}
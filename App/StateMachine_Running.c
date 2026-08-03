#include "StateMachine_Running.h"

AppState_t Running_OnStop(void)
{
    return STATE_WORK;
}

AppState_t Running_OnComplete(void)
{
    return STATE_WORK;
}
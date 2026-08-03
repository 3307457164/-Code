#include "StateMachine_Setup.h"

AppState_t Setup_OnKeyUp(void)
{
    return STATE_SETUP;
}

AppState_t Setup_OnKeyDown(void)
{
    return STATE_SETUP;
}

AppState_t Setup_OnConfirm(void)
{
    /* TODO: 选中"遥控学习"时切 STATE_LEARN */
    return STATE_SETUP;
}

AppState_t Setup_OnBack(void)
{
    return STATE_WORK;
}
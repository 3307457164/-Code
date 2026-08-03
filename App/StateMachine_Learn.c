#include "StateMachine_Learn.h"

AppState_t Learn_OnConfirm(void)
{
    /* TODO: 学习完成，回 Setup */
    return STATE_SETUP;
}

AppState_t Learn_OnBack(void)
{
    /* TODO: 放弃学习，回 Setup */
    return STATE_SETUP;
}
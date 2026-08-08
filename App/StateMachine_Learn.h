#ifndef __STATE_MACHINE_LEARN_H
#define __STATE_MACHINE_LEARN_H

#include "StateMachine.h"

void Learn_Init(void);          /* 进入 Learn：画配对菜单 */

AppState_t Learn_OnKeyUp(void);
AppState_t Learn_OnKeyDown(void);
AppState_t Learn_OnConfirm(void);
AppState_t Learn_OnBack(void);

#endif
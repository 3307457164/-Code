#ifndef __STATE_MACHINE_WORK_H
#define __STATE_MACHINE_WORK_H

#include "StateMachine.h"

AppState_t Work_OnKeyUp(void);
AppState_t Work_OnKeyDown(void);
AppState_t Work_OnStop(void);
AppState_t Work_OnLock(void);
AppState_t Work_OnPwdOk(void);

#endif
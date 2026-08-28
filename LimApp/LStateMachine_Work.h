#ifndef __LSTATE_MACHINE_WORK_H
#define __LSTATE_MACHINE_WORK_H

#include "LStateMachine.h"

void L_Work_Entry(void);
void L_Work_Tick(void);

void L_Warn_Entry(void);
void L_Warn_Tick(void);

L_State_t L_Work_OnUp(void);
L_State_t L_Work_OnDown(void);
L_State_t L_Work_OnConfirmLong(void);

#endif
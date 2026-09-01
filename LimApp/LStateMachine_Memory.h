#ifndef __LSTATE_MACHINE_MEMORY_H
#define __LSTATE_MACHINE_MEMORY_H

#include "LStateMachine.h"

void LMemory_Entry(void);
void LMemory_Tick(void);

LSM_State_t LMemory_OnKeyUp(void);
LSM_State_t LMemory_OnKeyDown(void);
LSM_State_t LMemory_OnConfirm(void);
LSM_State_t LMemory_OnReturn(void);
LSM_State_t LMemory_OnComplete(void);

#endif

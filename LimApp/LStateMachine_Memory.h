#ifndef __LSTATE_MACHINE_MEMORY_H
#define __LSTATE_MACHINE_MEMORY_H

#include "LStateMachine.h"

void LMemory_Entry(void);
void LMemory_Tick(void);
void LMemory_SetItem(u8 item);   /* 0=上缓行 1=下缓行 */

LSM_State_t LMemory_OnKeyUp(void);
LSM_State_t LMemory_OnKeyDown(void);
LSM_State_t LMemory_OnConfirm(void);
LSM_State_t LMemory_OnReturn(void);
LSM_State_t LMemory_OnComplete(void);

#endif

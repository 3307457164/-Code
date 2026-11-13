#ifndef __LSTATE_MACHINE_JOG_H
#define __LSTATE_MACHINE_JOG_H

#include "LStateMachine.h"

void LJog_Entry(void);
void LJog_Tick(void);

LSM_State_t LJog_OnUpPress(void);
LSM_State_t LJog_OnDownPress(void);
LSM_State_t LJog_OnUpRelease(void);
LSM_State_t LJog_OnDownRelease(void);
LSM_State_t LJog_OnReturn(void);

#endif

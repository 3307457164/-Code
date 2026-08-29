#ifndef __LSTATE_MACHINE_LEARN_H
#define __LSTATE_MACHINE_LEARN_H

#include "LStateMachine.h"

void LLearn_Entry(void);
void LLearn_Tick(void);

LSM_State_t LLearn_OnKeyUp(void);
LSM_State_t LLearn_OnKeyDown(void);
LSM_State_t LLearn_OnConfirm(void);
LSM_State_t LLearn_OnConfirmLong(void);
LSM_State_t LLearn_OnBack(void);

#endif

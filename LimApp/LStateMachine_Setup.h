#ifndef __LSTATE_MACHINE_SETUP_H
#define __LSTATE_MACHINE_SETUP_H

#include "LStateMachine.h"

void LSetup_Entry(void);
void LSetup_KeepIndex(void);
void LSetup_SetTravelCalibration(u8 up, u32 total_ms, u8 freq);
void LSetup_Tick(void);

LSM_State_t LSetup_OnKeyUp(void);
LSM_State_t LSetup_OnKeyDown(void);
LSM_State_t LSetup_OnKeyUpLong(void);
LSM_State_t LSetup_OnKeyDownLong(void);
LSM_State_t LSetup_OnKeyUpPress(void);
LSM_State_t LSetup_OnKeyDownPress(void);
LSM_State_t LSetup_OnConfirm(void);
LSM_State_t LSetup_OnConfirmLong(void);
LSM_State_t LSetup_OnBack(void);

#endif

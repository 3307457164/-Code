#ifndef __STATE_MACHINE_WORK_H
#define __STATE_MACHINE_WORK_H

#include "StateMachine.h"

void Work_Entry(void);           /* 进入 Work：画主界面 */
void Work_AnimTick(void);        /* 主循环 8ms 调一次（只做停止界面停留计时） */
void Work_ShowAngle(float ang);  /* 实时角度刷新（底部行左侧） */
void Work_ShowSpeed(u16 speed);  /* 实时速度刷新（底部行右侧） */

AppState_t Work_OnKeyUp(void);
AppState_t Work_OnKeyDown(void);
AppState_t Work_OnReturn(void);
AppState_t Work_OnConfirm(void);
AppState_t Work_OnPwdOk(void);
AppState_t Work_OnConfirmLong(void);

void OLED_BootAnimation(void);//开机动画
void OLED_ShowLogo(void);
#endif
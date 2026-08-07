#ifndef __STATE_MACHINE_SETUP_H
#define __STATE_MACHINE_SETUP_H

#include "StateMachine.h"

void Setup_Init(void);          /* 进入 Setup：菜单回第一项并画第一页 */
void Setup_ShowMenu(void);      /* 整页重画（换页时用） */
void Setup_AnimTick(void);      /* 动画帧：主循环每 ~8ms 调一次 */

AppState_t Setup_OnKeyUp(void);
AppState_t Setup_OnKeyDown(void);
AppState_t Setup_OnConfirm(void);
AppState_t Setup_OnBack(void);

#endif
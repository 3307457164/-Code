#ifndef __STATE_MACHINE_RUNNING_H
#define __STATE_MACHINE_RUNNING_H

#include "StateMachine.h"

/* ---- 运行子模式 ---- */
#define RUN_MODE_OPEN   1   /* 开门：大上箭头 + 运行 */
#define RUN_MODE_CLOSE  2   /* 关门：大下箭头 + 运行 */
#define RUN_MODE_STOP   3   /* 停止：大正方形 + 暂停三角，无标题 */

void Running_Entry(void);            /* 进入 Running：按模式画界面 */
void Running_Reset(void);

AppState_t Running_OnReturn(void);     /* 停止：切停止界面（不切回主界面） */
AppState_t Running_OnComplete(void); /* 电机到位：回主界面 */
AppState_t Running_StartOpen(void);
AppState_t Running_StartClose(void);
void Running_OnPosUpdate(float raw);   /* 每读到一次位置就喂一次 */
/**
 * @brief  云端停止：停机并返回 Work
 */
AppState_t Running_OnCloudStop(void);

/**
 * @brief  获取当前运行方向
 * @return RUN_MODE_OPEN/RUN_MODE_CLOSE/RUN_MODE_STOP
 */
u8 Running_GetMode(void);

/**
 * @brief  获取当前屏幕显示频率
 * @return Hz；停止时为 0
 */
u8 Running_GetSpeedHz(void);

/**
 * @brief  获取门体开度百分比 x10
 * @return 0~1000；0xFFFF 表示位置无效
 */
u16 Running_GetPositionX10(void);
#endif

/**
 * @file    StateMachine_Learn.h
 * @brief   遥控配对（Learn）状态 - 头文件
 */

#ifndef __STATE_MACHINE_LEARN_H
#define __STATE_MACHINE_LEARN_H

#include "StateMachine.h"

/* 1=限位模式外部调用 Learn */
extern u8 g_learn_external;

/**
 * @brief 进入 Learn：画配对菜单
 */
void Learn_Init(void);

/**
 * @brief 8ms 帧：菜单动画 + 配对收码/超时 + 提示停留
 */
void Learn_AnimTick(void);

/**
 * @brief 上键处理
 * @return 新状态（通常仍是 STATE_LEARN）
 */
AppState_t Learn_OnKeyUp(void);

/**
 * @brief 下键处理
 * @return 新状态（通常仍是 STATE_LEARN）
 */
AppState_t Learn_OnKeyDown(void);

/**
 * @brief 确认键处理
 * @return 新状态（通常仍是 STATE_LEARN）
 */
AppState_t Learn_OnConfirm(void);

/**
 * @brief 返回键处理
 * @return 新状态（菜单子模式返回 STATE_SETUP，其余留 STATE_LEARN）
 */
AppState_t Learn_OnBack(void);

/**
 * @brief 长按确认处理：配对列表里删除选中设备
 * @return 新状态（仍是 STATE_LEARN）
 */
AppState_t Learn_OnConfirmLong(void);

#endif

/**
 * @file    SysTick.h
 * @brief   系统心跳 - 1ms 节拍（Timer1 驱动）
 */
#ifndef __SYSTICK_H
#define __SYSTICK_H

#include "Type_def.h"

#define TASK_KEY_10MS 10
#define TASK_SM_5MS   5
#define TASK_ANIM_8MS 8
#define TASK_POS_100MS 100

/* 1ms 心跳计数（ISR.c 的 Timer1 中断里累加，u16 回绕自动处理） */
extern volatile u16 g_tick;

void SysTick_Init(void);                     /* 配置 Timer1 = 1ms 中断 */
u16  SysTick_GetTick(void);                  /* 读当前心跳 */
u8   SysTick_Timeout(u16 *last, u16 period); /* 周期到点判断（单位 ms） */

#endif
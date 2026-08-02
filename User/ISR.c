/**
 * @file    ISR.c
 * @brief   中断服务函数集中管理
 */

#include "ISR.h"

void ISR_Init(void)
{
}

/** @brief Timer0 中断：每 50us 轮询 WL531 电平 */
void Timer0_ISR_Handler(void) interrupt TMR0_VECTOR
{
    Wl531_Poll_50us();
}
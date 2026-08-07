/**
 * @file    SysTick.c
 * @brief   系统心跳 - 1ms 节拍（Timer1 驱动）
 * @note    本文件只配置定时器 + 提供接口，ISR 在 User\ISR.c 里做 g_tick++
 */
#include "SysTick.h"
#include "STC8G_H_Timer.h"
#include "STC8G_H_NVIC.h"

volatile u16 g_tick;   /* 1ms 心跳（ISR 里累加） */

/* Timer3: 16 位自动重装, 1T, 24000 周期 @24MHz = 1ms */
void SysTick_Init(void)
{
    TIM_InitTypeDef tim;

    g_tick = 0;
    tim.TIM_Mode      = TIM_16BitAutoReload;
    tim.TIM_ClkSource = TIM_CLOCK_1T;
    tim.TIM_ClkOut    = DISABLE;
    tim.TIM_Value     = 65536 - 24000;   /* 24MHz / 24000 = 1ms */
    tim.TIM_PS        = 0;
    tim.TIM_Run       = ENABLE;
    Timer_Inilize(Timer3, &tim);        /* Timer1 被 UART1 占用，改用 Timer3 */
    NVIC_Timer3_Init(ENABLE, Priority_1);
}

u16 SysTick_GetTick(void)
{
    return g_tick;
}

u8 SysTick_Timeout(u16 *last, u16 period)
{
    if ((u16)(SysTick_GetTick() - *last) >= period)
    {
        *last = SysTick_GetTick();
        return 1;
    }
    return 0;
}
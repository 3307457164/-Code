/**
 * @file    Interlock.c
 * @brief   双门互锁输入输出实现
 *
 * P3.4 输出高电平时，互锁端子输出低电平。
 * P3.5 为高电平有效输入，外部互锁端子为低电平时 MCU 引脚为高。
 */

#include "Interlock.h"
#include "Param.h"
#include "Config.h"
#include "STC8G_H_GPIO.h"

#define INTERLOCK_OUT_PIN   GPIO_Pin_4   /* P3.4 */
#define INTERLOCK_IN_PIN    GPIO_Pin_5   /* P3.5 */

static u8 s_enabled;
static u8 s_door_closed;

static u8 Interlock_InputActive(void)
{
    return ((P3 & INTERLOCK_IN_PIN) != 0) ? 1 : 0;
}

void Interlock_Init(void)
{
    P3_MODE_OUT_PP(INTERLOCK_OUT_PIN);
    P34 = 1;                              /* 上电默认互锁有效 */

    P3_MODE_IN_HIZ(INTERLOCK_IN_PIN);
    P3_PULL_UP_DISABLE(INTERLOCK_IN_PIN);
    P3_DIGIT_IN_ENABLE(INTERLOCK_IN_PIN);

    s_enabled = g_interlock_enabled ? 1 : 0;
    s_door_closed = 0;
    P34 = s_enabled ? 1 : 0;
}

void Interlock_Update(u8 door_closed)
{
    s_door_closed = door_closed ? 1 : 0;
    P34 = (s_enabled && !s_door_closed) ? 1 : 0;
}

void Interlock_SetEnabled(u8 enabled)
{
    if (enabled && !s_enabled)
        s_door_closed = 0;

    s_enabled = enabled ? 1 : 0;
    g_interlock_enabled = s_enabled;
    Interlock_Update(s_door_closed);
}

u8 Interlock_GetEnabled(void)
{
    return s_enabled ? 1 : 0;
}

u8 Interlock_CanOpen(void)
{
    if (!s_enabled)
        return 1;

    return Interlock_InputActive() ? 0 : 1;
}

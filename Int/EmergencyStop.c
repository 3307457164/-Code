/**
 * @file    EmergencyStop.c
 * @brief   Emergency stop input and latch implementation.
 *
 * P1.3 is active low. Timer3 samples the level every 1ms. The actual motor
 * stop is performed from the main context.
 */

#include "EmergencyStop.h"
#include "Config.h"
#include "STC8H.h"
#include "STC8G_H_GPIO.h"
#include "Key.h"

#define EMERGENCY_STOP_PIN      GPIO_Pin_3
#define EMERGENCY_STOP_MASK     0x08

static volatile u8 s_emergency_latched;

static u8 EmergencyStop_InputIsLow(void)
{
    return ((P1 & EMERGENCY_STOP_MASK) == 0) ? 1 : 0;
}

void EmergencyStop_Init(void)
{
    s_emergency_latched = 0;

    /* P1.3: high-impedance input with internal pull-up. */
    P1_MODE_IN_HIZ(EMERGENCY_STOP_PIN);
    P1_PULL_UP_ENABLE(EMERGENCY_STOP_PIN);
    P1_DIGIT_IN_ENABLE(EMERGENCY_STOP_PIN);

    /* Latch immediately if the input is already active at power-up. */
    if (EmergencyStop_InputIsLow())
        s_emergency_latched = 1;
}

void EmergencyStop_Poll1ms(void)
{
    if (EmergencyStop_InputIsLow())
        s_emergency_latched = 1;
}

u8 EmergencyStop_IsLatched(void)
{
    return s_emergency_latched ? 1 : 0;
}

u8 EmergencyStop_IsInputActive(void)
{
    return EmergencyStop_InputIsLow();
}

u8 EmergencyStop_IsConfirmHeld(void)
{
    return ((KEY_PORT & KEY_CONFIRM_PIN) == 0) ? 1 : 0;
}

void EmergencyStop_ClearLatch(void)
{
    s_emergency_latched = 0;
}

/**
 * @file    EmergencyStop.c
 * @brief   紧急停止输入与锁存实现。
 *
 * P1.3 为低电平有效的急停输入。Timer3 每 1ms 采样一次电平，
 * 中断和主循环只负责置位锁存，实际电机停机由主循环完成。
 */

#include "EmergencyStop.h"
#include "Config.h"
#include "STC8H.h"
#include "STC8G_H_GPIO.h"
#include "Key.h"

#define EMERGENCY_STOP_PIN      GPIO_Pin_3
#define EMERGENCY_STOP_MASK     0x08

static volatile u8 s_emergency_latched;

/**
 * @brief  读取急停输入是否为低电平。
 *
 * @return 1=低电平，0=高电平
 */
static u8 EmergencyStop_InputIsLow(void)
{
    return ((P1 & EMERGENCY_STOP_MASK) == 0) ? 1 : 0;
}

/**
 * @brief  初始化 P1.3 急停输入。
 */
void EmergencyStop_Init(void)
{
    s_emergency_latched = 0;

    /* P1.3：高阻输入，开启内部上拉。 */
    P1_MODE_IN_HIZ(EMERGENCY_STOP_PIN);
    P1_PULL_UP_ENABLE(EMERGENCY_STOP_PIN);
    P1_DIGIT_IN_ENABLE(EMERGENCY_STOP_PIN);

    /* 上电时急停已经按下，立即锁存。 */
    if (EmergencyStop_InputIsLow())
        s_emergency_latched = 1;
}

/**
 * @brief  1ms 周期采样急停输入。
 */
void EmergencyStop_Poll1ms(void)
{
    if (EmergencyStop_InputIsLow())
        s_emergency_latched = 1;
}

/**
 * @brief  查询急停锁存状态。
 */
u8 EmergencyStop_IsLatched(void)
{
    return s_emergency_latched ? 1 : 0;
}

/**
 * @brief  查询急停输入电平。
 */
u8 EmergencyStop_IsInputActive(void)
{
    return EmergencyStop_InputIsLow();
}

/**
 * @brief  查询本地确认键是否按下。
 */
u8 EmergencyStop_IsConfirmHeld(void)
{
    return ((KEY_PORT & KEY_CONFIRM_PIN) == 0) ? 1 : 0;
}

/**
 * @brief  清除急停锁存。
 */
void EmergencyStop_ClearLatch(void)
{
    s_emergency_latched = 0;
}

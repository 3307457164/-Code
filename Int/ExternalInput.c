/**
 * @file    ExternalInput.c
 * @brief   外部隔离输入实现
 *
 * P2.0、P3.6、P3.7 任一端子输入高电平均视为同一个外部反向请求。
 * 高电平连续稳定 20ms 后只触发一次，全部端子恢复低电平并稳定
 * 20ms 后才重新允许触发。
 */

#include "ExternalInput.h"
#include "Config.h"
#include "STC8H.h"
#include "STC8G_H_GPIO.h"

#define EXTERNAL_INPUT_P20_PIN      GPIO_Pin_0
#define EXTERNAL_INPUT_P36_PIN      GPIO_Pin_6
#define EXTERNAL_INPUT_P37_PIN      GPIO_Pin_7
#define EXTERNAL_INPUT_P3_MASK      (EXTERNAL_INPUT_P36_PIN | EXTERNAL_INPUT_P37_PIN)

#define EXTERNAL_INPUT_DEBOUNCE_MS  20u

static volatile u8 s_trigger_pending;
static u8 s_armed = 1;
static u8 s_high_ms;
static u8 s_low_ms;

static u8 ExternalInput_AnyHigh(void)
{
    return ((P2 & EXTERNAL_INPUT_P20_PIN) != 0 ||
            (P3 & EXTERNAL_INPUT_P3_MASK) != 0) ? 1 : 0;
}

void ExternalInput_Init(void)
{
    P2_MODE_IN_HIZ(EXTERNAL_INPUT_P20_PIN);
    P2_PULL_UP_DISABLE(EXTERNAL_INPUT_P20_PIN);
    P2_DIGIT_IN_ENABLE(EXTERNAL_INPUT_P20_PIN);

    P3_MODE_IN_HIZ(EXTERNAL_INPUT_P3_MASK);
    P3_PULL_UP_DISABLE(EXTERNAL_INPUT_P3_MASK);
    P3_DIGIT_IN_ENABLE(EXTERNAL_INPUT_P3_MASK);

    s_trigger_pending = 0;
    s_armed = 1;
    s_high_ms = 0;
    s_low_ms = 0;
}

void ExternalInput_Poll1ms(void)
{
    if (ExternalInput_AnyHigh())
    {
        s_low_ms = 0;
        if (s_armed)
        {
            if (++s_high_ms >= EXTERNAL_INPUT_DEBOUNCE_MS)
            {
                s_high_ms = 0;
                s_armed = 0;
                s_trigger_pending = 1;
            }
        }
    }
    else
    {
        s_high_ms = 0;
        if (!s_armed)
        {
            if (++s_low_ms >= EXTERNAL_INPUT_DEBOUNCE_MS)
            {
                s_low_ms = 0;
                s_armed = 1;
            }
        }
    }
}

u8 ExternalInput_TakeTrigger(void)
{
    u8 save_ea;
    u8 trigger;

    save_ea = EA;
    EA = 0;
    trigger = s_trigger_pending;
    s_trigger_pending = 0;
    EA = save_ea;

    return trigger;
}

/**
 * @file    LimitOutput.c
 * @brief   上下限位到位输出实现
 */

#include "LimitOutput.h"
#include "Config.h"
#include "STC8G_H_GPIO.h"

#define LIMIT_OUT_UPPER_PIN  GPIO_Pin_3   /* P2.3 */
#define LIMIT_OUT_LOWER_PIN  GPIO_Pin_2   /* P2.2 */
#define LIMIT_OUT_LAMP_PIN   GPIO_Pin_1   /* P2.1 */

static u8 s_upper_active;
static u8 s_lower_active;

/**
 * @brief 初始化上下限位输出为推挽低电平
 */
void LimitOutput_Init(void)
{
    P2_MODE_OUT_PP(LIMIT_OUT_UPPER_PIN);
    P2_MODE_OUT_PP(LIMIT_OUT_LOWER_PIN);
    P2_MODE_OUT_PP(LIMIT_OUT_LAMP_PIN);

    P23 = 0;
    P22 = 0;
    P21 = 0;
    s_upper_active = 0;
    s_lower_active = 0;
}

/**
 * @brief 更新上下限位输出
 */
void LimitOutput_Update(u8 upper_active, u8 lower_active)
{
    s_upper_active = upper_active ? 1 : 0;
    s_lower_active = lower_active ? 1 : 0;
    P23 = upper_active ? 1 : 0;
    P22 = lower_active ? 1 : 0;
}

void LimitOutput_SetLamp(u8 active)
{
    P21 = active ? 1 : 0;
}

void LimitOutput_GetState(u8 *upper_active, u8 *lower_active)
{
    if (upper_active)
        *upper_active = s_upper_active;
    if (lower_active)
        *lower_active = s_lower_active;
}

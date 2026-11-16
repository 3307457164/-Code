/**
 * @file    LimitOutput.c
 * @brief   上下限位到位输出实现
 */

#include "LimitOutput.h"
#include "Config.h"
#include "STC8G_H_GPIO.h"

#define LIMIT_OUT_UPPER_PIN  GPIO_Pin_3   /* P2.3 */
#define LIMIT_OUT_LOWER_PIN  GPIO_Pin_2   /* P2.2 */

/**
 * @brief 初始化上下限位输出为推挽低电平
 */
void LimitOutput_Init(void)
{
    P2_MODE_OUT_PP(LIMIT_OUT_UPPER_PIN);
    P2_MODE_OUT_PP(LIMIT_OUT_LOWER_PIN);

    P23 = 0;
    P22 = 0;
}

/**
 * @brief 更新上下限位输出
 */
void LimitOutput_Update(u8 upper_active, u8 lower_active)
{
    P23 = upper_active ? 1 : 0;
    P22 = lower_active ? 1 : 0;
}

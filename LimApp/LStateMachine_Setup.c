#include "LStateMachine_Setup.h"
#include "OLED.h"
#include "Param.h"

extern u8 g_lang_cn;

/**
 * @brief 进入限位设置界面（占位）
 */
void L_Setup_Entry(void)
{
    OLED_Clear();
    if (g_lang_cn)
        OLED_ShowString(0, 16, (char *)"设置功能待加入", OLED_8X16);
    else
        OLED_ShowString(0, 16, (char *)"Setup pending", OLED_8X16);
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 设置界面心跳
 */
void L_Setup_Tick(void)
{
}

/**
 * @brief 返回键回 Work
 */
L_State_t L_Setup_OnBack(void)
{
    return L_STATE_WORK;
}
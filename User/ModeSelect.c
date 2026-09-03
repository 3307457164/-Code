#include "ModeSelect.h"
#include "OLED.h"
#include "Key.h"
#include "Param.h"
#include "STC8G_H_Delay.h"

extern u8 g_lang_cn;

/**
 * @brief 开机选择语言：上键短按中文，下键短按英文
 * @return 1=中文 0=英文
 */
static u8 ModeSelect_Language(void)
{
    u8 ev;

    OLED_Clear();
    OLED_ShowString(0, 0, (char *)"请选择语言", OLED_8X16);
    OLED_ShowString(0, 16, (char *)"1.中文", OLED_8X16);
    OLED_ShowString(0, 32, (char *)"2.English", OLED_8X16);
    OLED_ShowString(0, 48, (char *)"上键:1 下键:2", OLED_8X16);
    OLED_UpdateArea(0, 0, 128, 64);

    while (1)
    {
        while ((ev = Key_GetEvent()) != KEY_NONE)
        {
            if (ev == KEY_UP_SHORT)
                return 1;
            if (ev == KEY_DOWN_SHORT)
                return 0;
        }

        delay_ms(10);
    }
}

/**
 * @brief 开机选择控制模式：上键短按编码器，下键短按限位
 * @return CONTROL_ENCODER 或 CONTROL_LIMIT
 */
static u8 ModeSelect_Control(void)
{
    u8 ev;

    OLED_Clear();

    if (g_lang_cn)
    {
        OLED_ShowString(0, 0, (char *)"请选择控制模式", OLED_8X16);
        OLED_ShowString(0, 16, (char *)"1.编码器", OLED_8X16);
        OLED_ShowString(0, 32, (char *)"2.限位开关", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"上键:1 下键:2", OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 0, (char *)"Select Mode", OLED_8X16);
        OLED_ShowString(0, 16, (char *)"1.Encoder", OLED_8X16);
        OLED_ShowString(0, 32, (char *)"2.Limit", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"Up:1 Dn:2", OLED_8X16);
    }

    OLED_UpdateArea(0, 0, 128, 64);

    while (1)
    {
        while ((ev = Key_GetEvent()) != KEY_NONE)
        {
            if (ev == KEY_UP_SHORT)
                return CONTROL_ENCODER;
            if (ev == KEY_DOWN_SHORT)
                return CONTROL_LIMIT;
        }

        delay_ms(10);
    }
}


/**
 * @brief 开机选择电机安装方向：上键右装(正向)，下键左装(反向)
 * @return 0=右装正向 1=左装反向
 */
static u8 ModeSelect_Direction(void)
{
    u8 ev;

    OLED_Clear();

    if (g_lang_cn)
    {
        OLED_ShowString(0, 0, (char *)"请选择电机方向", OLED_8X16);
        OLED_ShowString(0, 16, (char *)"1.电机装门右边", OLED_8X16);
        OLED_ShowString(0, 32, (char *)"2.电机装门左边", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"上键:1 下键:2", OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 0, (char *)"Motor Side", OLED_8X16);
        OLED_ShowString(0, 16, (char *)"1.Right", OLED_8X16);
        OLED_ShowString(0, 32, (char *)"2.Left", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"Up:1 Dn:2", OLED_8X16);
    }

    OLED_UpdateArea(0, 0, 128, 64);

    while (1)
    {
        while ((ev = Key_GetEvent()) != KEY_NONE)
        {
            if (ev == KEY_UP_SHORT)
                return 0;   /* 右装：正向 */
            if (ev == KEY_DOWN_SHORT)
                return 1;   /* 左装：反向 */
        }

        delay_ms(10);
    }
}
/**
 * @brief 开机模式选择入口
 */
void ModeSelect_Start(void)
{
    u8 lang;
    u8 ctrl;

    if (g_boot_flag != 0)
        return;

    Key_ClearAll();

    lang = ModeSelect_Language();
    g_lang_cn = lang;

    ctrl = ModeSelect_Control();
    g_control_mode = ctrl;

    g_motor_rev = ModeSelect_Direction();
    g_boot_flag = 1;

    Param_Save();
}
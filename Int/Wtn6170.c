#include "Wtn6170.h"
extern u8 g_lang_cn;   /* 1=中文 0=英文，定义在 StateMachine_Setup.c */

static void WTN_CLK(u8 value)
{
		P01 = value;
}

static void WTN_DATA(u8 value)
{
		P00 = value;
}

void Wtn6170_Init(void)
{
    GPIO_InitTypeDef gpio;

    gpio.Mode = GPIO_OUT_PP;
    gpio.Pin  = WTN_CLK_PIN;
    GPIO_Inilize(WTN_CLK_PORT, &gpio);

    gpio.Pin  = WTN_DATA_PIN;
    GPIO_Inilize(WTN_DATA_PORT, &gpio);

    WTN_CLK(1);
    WTN_DATA(1);
}

/**
 * @brief 触发播放指定语音段
 * @param addr 语音地址 (0x00~0xFF)
 */
void Wtn6170_Play(u8 addr)
{
    u8 i;

    WTN_DATA(0);                            /* 起始位: DATA=0 */
    delay_ms(5);

    for (i = 0; i < 8; i++)             /* 8bit 地址, LSB first */
    {
        if (addr & 0x01)
            WTN_DATA(1);
        else
            WTN_DATA(0);

        WTN_CLK(0);
        delay_ms(1);
        WTN_CLK(1);
        delay_ms(1);

        addr >>= 1;
    }

    WTN_DATA(1);                            /* 停止位: DATA=1 */
    delay_ms(5);
}

/**
 * @brief 根据当前界面语言选择中文或英文语音播放
 * @param cn_addr 中文语音地址
 * @param en_addr 英文语音地址
 */
void Wtn6170_PlayLang(u8 cn_addr, u8 en_addr)
{
    Wtn6170_Play(g_lang_cn ? cn_addr : en_addr);
}

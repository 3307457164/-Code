/**
 * @file    main.c
 * @brief   卷闸门控制 - 业务逻辑板主程序
 *          OLED显示 / 按键扫描 / 遥控解码 / 串口调试
 */

#include "STC8H.h"
#include "Debug.h"
#include "Key.h"
#include "OLED.h"
#include "wl531.h"
#include "Wtn6170.h"
#include "Motor.h"

static float BytesToFloat(u8 *p)
{
    u32 bits;
    bits = ((u32)p[3] << 24) | ((u32)p[2] << 16) | ((u32)p[1] << 8) | p[0];
    return *((float *)&bits);
}

static void FloatToLittleBytes(u8 *p, float f)
{
    u32 bits = *((u32 *)&f);
    p[0] = (u8)(bits >>  0);
    p[1] = (u8)(bits >>  8);
    p[2] = (u8)(bits >> 16);
    p[3] = (u8)(bits >> 24);
}

void main()
{
    u8 re_buf=0;
    EAXSFR();

    Debug_Init();
    Key_Init();
    Motor_Init();
    EA = 1;
    delay_ms(2000);
    printf("Init Succes\r\n");
    delay_ms(250);
    delay_ms(250);
    delay_ms(250);
    delay_ms(250);
    delay_ms(250);
    delay_ms(250);
    delay_ms(250);
    delay_ms(250);
    delay_ms(250);
    delay_ms(250);
    delay_ms(250);
    delay_ms(250);

        /* 读设备地址 */
    if (Motor_ReadReg(0x54, 1, &re_buf) > 0)printf("addr=%02bX, ", re_buf);
    else printf("addr=FAIL, ");

    while(1)
    {
        float pos, speed;
        u8 key_num=0;
        key_num = Key_GetEvent();
        Key_Scan_10ms();
        if (key_num!=KEY_NONE)
        {
						if (key_num == KEY_UP_SHORT)
						{
								u8 raw[] = {0xC5, 0x2C, 0x08, 0x00, 0x00, 0x48, 0x42, 0x00, 0x80, 0x8C, 0x43, 0xB3};
								u8 i;

								/* 先确保位置模式 */
								{
										u8 m = MODE_POSITION;
										Motor_WriteReg(REG_OPERATION_MODE, 1, &m);
										delay_ms(100);
								}

								/* 逐字节裸发文档示例帧 */
								for (i = 0; i < 12; i++)
								{
										S2BUF = raw[i];
										while (!(S2CON & 0x02));
										S2CON &= ~0x02;
								}

								delay_ms(2000);
								printf("pos after: %.1f\r\n", Motor_GetPosition());
						}
            else if(key_num == KEY_LOCK_SHORT)
            {
                Motor_Stop();
                printf("Stop");
            }
        }
        delay_ms(10);
    }
}
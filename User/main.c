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
                u8 m, buf[8];
                float cur, target;

                /* 1) 模式回 7（VFD 默认值，外包固件就用这个） */
                m = 7;
                Motor_WriteReg(0x02, 1, &m);
                delay_ms(100);

                /* 2) 速度指令：写 0x04，4字节 */
                FloatToLittleBytes(buf, 10.0f);          /* 速度 Hz，先小点，安全 */
                Motor_WriteReg(0x04, 4, buf);
                delay_ms(100);

                /* 3) 目标：写 0x0C，8字节 = 速度+位置，连发两次（外包固件就是发两次） */
                cur = Motor_GetPosition();
                target = cur + 30.0f;                    /* 目标 = 当前+30°，可改 -30 试反方向 */
                FloatToLittleBytes(buf + 0, 10.0f);
                FloatToLittleBytes(buf + 4, target);
                Motor_WriteReg(0x0C, 8, buf);
                delay_ms(100);
                Motor_WriteReg(0x0C, 8, buf);

                delay_ms(3000);
                printf("cur=%.1f tgt=%.1f now=%.1f\r\n", cur, target, Motor_GetPosition());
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
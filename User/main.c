/**
 * @file    main.c
 * @brief   ¾íÕ¢ÃÅ¿ØÖÆ - ÒµÎñÂß¼­°åÖ÷³ÌÐò
 *          OLEDÏÔÊ¾ / °´¼üÉ¨Ãè / Ò£¿Ø½âÂë / ´®¿Úµ÷ÊÔ
 */

#include "STC8H.h"
#include "Debug.h"
#include "Key.h"
#include "OLED.h"
#include "wl531.h"
#include "Wtn6170.h"
#include "Motor.h"

void main()
{
    u8 key = 0;
    float motor_pos=0;
    static u16 pos_tick=0;
    u8 ver_buf[4];
    //Wl531_Result code_data;

    EAXSFR();

    Debug_Init();
    Key_Init();
    Motor_Init();
    EA = 1;
    #if 0
    Key_Init();
    Wl531_Init();
    EA = 1;
    #endif 
    delay_ms(2000);
    #if 0                        
    Wtn6170_Init();
    Wtn6170_Play(0x01);
    #endif
    printf("Init Succes\r\n");
    delay_ms(2000);
    /* ¶Á¹Ì¼þ°æ±¾²âÊÔ£º¼Ä´æÆ÷ 0x40£¬³¤¶È 4 */
    if (Motor_ReadReg(0x40, 4, ver_buf) > 0)
    {
        printf("Firmware: %bd.%bd\r\n", ver_buf[0], ver_buf[1]);
    }
    else
    {
        printf("VFD no response!\r\n");
    }
    while(1)
    {
        #if 1
        Key_Scan_10ms();            
        //code_data = Wl531_GetCode();
        key = Key_GetEvent();

        if (key != KEY_NONE)
        {
            printf("keynum:%bd\r\n", key);
            if (key == KEY_UP_SHORT)
            {
                Motor_RunToPos(50.0,180.0);
                printf("RunToPos\r\n");
            }
            else if (key == KEY_DOWN_SHORT)
            {
                Motor_Stop();
                printf("stop\r\n");
            } 
        }
        if ((pos_tick++)>500)
        {
            motor_pos = Motor_GetPosition();
            printf("motor_pos:%.1f\r\n",motor_pos);
        }

/*         if (code_data.valid)
        {
            printf("RF:0x%06lX\r\n", code_data.value);
        } */

        delay_ms(10);
        #endif
    }
}
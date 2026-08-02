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

void main()
{
    u8 key = 0;
    Wl531_Result code_data;

    EAXSFR();

    Key_Init();
    Debug_Init();
    Wl531_Init();
    EA = 1;                         /* 开启全局中断，Timer0 开始工作 */

    printf("Init Succes\r\n");

    while(1)
    {
        Key_Scan_10ms();            /* 按键扫描（每 10ms 调用一次） */
        code_data = Wl531_GetCode();
        key = Key_GetEvent();

        if (key != KEY_NONE)
        {
            printf("keynum:%bd\r\n", key);
        }

        if (code_data.valid)
        {
            printf("RF:0x%06lX\r\n", code_data.value);
        }

        delay_ms(10);
    }
}
#include "STC8H.h"
#include "Debug.h"
#include "Key.h"
#include "OLED.h"

void main()
{
	u8 key = 0;
    EAXSFR();
	Key_Init();
    Debug_Init();
    OLED_Init();
    OLED_ShowString(0,0,"hello AI8H8K¾í",OLED_8X16);
    OLED_ShowString(0,16,"J",OLED_8X16);
    OLED_ShowString(0,32,"M",OLED_8X16);
    OLED_ShowString(0,48,"N",OLED_8X16);
    OLED_Update();
	delay_ms(100);
    printf("Init Succes\r\n");
    while(1)
    {
        Key_Scan_10ms();
        key = Key_GetEvent();
        if (key != KEY_NONE)
        {
            printf("keynum:%bd\r\n",key);
        }
        delay_ms(10);
    }
}
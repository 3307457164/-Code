#include "STC8H.h"
#include "Debug.h"
#include "Key.h"

void main()
{
	u8 key = 0;
    EAXSFR();
	Debug_Init();
	Key_Init();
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
#include "STC8H.h"
#include "Debug.h"

void main()
{
	int cnt = 0;
    EAXSFR();
	Debug_Init();
	
    while(1)
    {
        printf("cnt = %d\r\n", cnt++);
    }
}
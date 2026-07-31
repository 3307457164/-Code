#include "STC8H.h"
#include "Debug.h"

void main()
{
    EAXSFR();
	Debug_Init();
    while(1)
    {
        debug_println("test_start");
    }
}
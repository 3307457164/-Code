/**
 * @file    Debug.c
 * @brief   调试串口 - 实现
 *          使用 UART1 (P3.0 RXD / P3.1 TXD)
 *          Timer2 做独立波特率发生器，波特率 115200-8N1
 *          仅 TX，不使用中断
 */

#include "Debug.h"


/**
 * @brief 初始化调试串口
 */
void Debug_Init(void)
{
    COMx_InitDefine com;

    com.UART_Mode     = UART_8bit_BRTx;
    com.UART_BRT_Use  = BRT_Timer1;
    com.UART_BaudRate = 115200ul;
    com.UART_RxEnable = DISABLE;

    UART_Configuration(UART1, &com);
    TI = 1;    /* 允许首次发送 */
}

/**
 * @brief 发送字符串 + 自动换行
 * @param str 待发送字符串
 */
void debug_println(const char *str)
{
    while (*str) {
        SBUF = *str++;
        while (!TI);
        TI = 0;
    }
    SBUF = '\r'; while (!TI); TI = 0;
    SBUF = '\n'; while (!TI); TI = 0;
}

/**
 * @brief 发送两个标记字符并换行
 */
void debug_trace2(u8 a, u8 b)
{
    SBUF = a; while (!TI); TI = 0;
    SBUF = b; while (!TI); TI = 0;
    SBUF = '\r'; while (!TI); TI = 0;
    SBUF = '\n'; while (!TI); TI = 0;
}


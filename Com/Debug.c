/**
 * @file    debug.c
 * @brief   调试串口 - 实现
 *          使用 UART1 (P3.0 RXD / P3.1 TXD)，波特率 115200-8N1。
 *          Timer2 做独立波特率发生器，不占用 Timer0/Timer1。
 */

#include "Debug.h"
#include "STC8H.h"
#include "Config.h"

/**
 * @brief 初始化调试串口
 */
void Debug_Init(void)
{
    /* 串口模式 1：8 位数据 + 可变波特率 */
    SCON = 0x50;

    /* Timer2 做 UART1 波特率发生器 */
    AUXR |= 0x01;    /* S1ST2 = 1 */

    /* 波特率 = MAIN_Fosc / 4 / (65536 - [T2H:T2L])
       115200 = 24000000 / 4 / 52.08 ≈ 52 */
    T2L = (65536UL - MAIN_Fosc / 4 / 115200UL) & 0xFF;
    T2H = (65536UL - MAIN_Fosc / 4 / 115200UL) >> 8;

    AUXR |= 0x10;    /* T2R = 1，启动 Timer2 */

    TI = 1;          /* 允许首次发送 */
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
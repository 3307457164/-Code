/**
 * @file    ISR.c
 * @brief   中断服务函数集中管理
 */

#include "ISR.h"
#include "EmergencyStop.h"
#include "ExternalInput.h"

void ISR_Init(void)
{
}

/** @brief Timer0 中断：每 50us 轮询 WL531 电平 */
void Timer0_ISR_Handler(void) interrupt TMR0_VECTOR
{
    Wl531_Poll_50us();
}

/** @brief UART2 接收中断：填充 RX2_Buffer */
void UART2_ISR_Handler(void) interrupt UART2_VECTOR
{
    if (S2CON & 0x01)                       /* RI2 */
    {
        S2CON &= ~0x01;                     /* 清 RI2 */
        RX2_Buffer[COM2.RX_Cnt] = S2BUF;
        if (COM2.RX_Cnt < COM_RX2_Lenth)
            COM2.RX_Cnt++;
        COM2.RX_TimeOut = TimeOutSet2;
    }
}

/** @brief Timer3 中断：1ms 系统心跳 */
void Timer3_ISR_Handler(void) interrupt TMR3_VECTOR
{
    static u8 key_div;
    g_tick++;
    EmergencyStop_Poll1ms();
    ExternalInput_Poll1ms();
    if (++key_div >= 10)          /* 每 10ms 扫一次按键 */
    {
        key_div = 0;
        Key_Scan_10ms();
    }
}

/**
 * @brief  UART4 中断服务函数
 *
 * @note   RI4 置位表示收到一个字节，提交给 FS_DTU 接收队列。
 * @note   TI4 置位表示发送完成，清除 UART4 发送忙标志。
 */
void UART4_ISR_Handler(void) interrupt UART4_VECTOR
{
    if (S4CON & 0x01)
    {
        FS_DTU_RxIsrByte(S4BUF);
        S4CON &= ~0x01;
    }

    if (S4CON & 0x02)
    {
        S4CON &= ~0x02;
        COM4.B_TX_busy = 0;
    }
}

#include "Motor.h"
#include "STC8G_H_Delay.h"

/**
 * @brief CRC8 校验（多项式 0x31，初值 0xFF，左移）
 */
static u8 Motor_CRC8(u8 *buf, u8 len)
{
    u8 crc = 0xFF;
    u8 i, j;

    for (i = 0; i < len; i++)
    {
        crc ^= buf[i];
        for (j = 0; j < 8; j++)
        {
            if (crc & 0x80)
                crc = (crc << 1) ^ 0x31;
            else
                crc <<= 1;
        }
    }
    return crc;
}

/* 小端字节序 → C51 float */
static float Motor_LittleToFloat(u8 *p)
{
    u32 bits;
    bits = ((u32)p[3] << 24) | ((u32)p[2] << 16) | ((u32)p[1] << 8) | p[0];
    return *((float *)&bits);
}

/* C51 float → 小端字节序 */
static void Motor_FloatToLittle(u8 *p, float f)
{
    u32 bits = *((u32 *)&f);
    p[0] = (u8)(bits >>  0);
    p[1] = (u8)(bits >>  8);
    p[2] = (u8)(bits >> 16);
    p[3] = (u8)(bits >> 24);
}

/**
 * @brief 发送命令帧并等待应答（含 CRC 校验）
 * @param frame 命令帧数据（不含 CRC）
 * @param len   帧长度（字节）
 * @param resp  应答数据缓冲区（仅数据部分，不含长度字节和 CRC）
 * @return 应答数据长度（字节），0 表示超时或 CRC 错误
 */
static u8 Motor_SendFrame(u8 *frame, u8 len, u8 *resp)
{
    u8 i, crc, rx_crc;
    u16 timeout;
    u8 rx_len;

    COM2.RX_Cnt = 0;

    /* 发送帧 + CRC */
    crc = Motor_CRC8(frame, len);
    for (i = 0; i < len; i++)
    {
        S2BUF = frame[i];
        while (!(S2CON & 0x02));
        S2CON &= ~0x02;
    }
    S2BUF = crc;
    while (!(S2CON & 0x02));
    S2CON &= ~0x02;

    /* 等第一个字节（应答长度） */
    timeout = 0;
    while (COM2.RX_Cnt == 0)
    {
        delay_ms(1);
        if (++timeout > MOTOR_RESP_TIMEOUT)
        {
            COM2.RX_Cnt = 0;
            return 0;
        }
    }

    rx_len = RX2_Buffer[0];

    /* 等剩余字节：rx_len 数据 + 1 CRC */
    timeout = 0;
    while (COM2.RX_Cnt < (u16)(rx_len + 2))
    {
        delay_ms(1);
        if (++timeout > MOTOR_RESP_TIMEOUT)
        {
            COM2.RX_Cnt = 0;
            return 0;
        }
    }

    /* CRC 校验：[length][data...] 对 rx_len+1 字节计算，与末尾比对 */
    rx_crc = Motor_CRC8(RX2_Buffer, (u8)(rx_len + 1));
    if (rx_crc != RX2_Buffer[rx_len + 1])
    {
        COM2.RX_Cnt = 0;
        return 0;
    }

    /* 拷贝数据（跳过长度字节） */
    for (i = 0; i < rx_len; i++)
        resp[i] = RX2_Buffer[1 + i];

    COM2.RX_Cnt = 0;
    return rx_len;
}

/**
 * @brief 初始化电机驱动串口 (UART2, P1.0 RXD / P1.1 TXD, 9600)
 */
void Motor_Init(void)
{
    COMx_InitDefine com;

    com.UART_Mode     = UART_8bit_BRTx;
    com.UART_BaudRate = 9600;
    com.UART_RxEnable = ENABLE;

    UART_Configuration(UART2, &com);

    /* ★ 1. P1.1 配成推挽输出（STC8H 复位后 P1 默认高阻！） */
    P1M1 &= ~0x02;
    P1M0 |=  0x02;

    /* ★ 2. 强制 8 位模式（STC8G 库漏清了 SM1_2） */
    S2CON &= ~0xC0;     /* 清 SM0_2 + SM1_2，保留 REN_2 接收使能 */

    /* 3. UART2 引脚映射 P1.0/P1.1 */
    P_SW2 &= ~0x01;

    /* 4. 开启 UART2 接收中断 */
    IE2 |= 0x01;
}

/**
 * @brief 写变频器寄存器
 */
//u8 Motor_WriteReg(u8 reg, u8 len, u8 *dat)
//{
//    u8 frame[16];
//    u8 dummy[16];
//    u8 i;

//    frame[0] = VFD_ADDR_WRITE;
//    frame[1] = reg;
//    frame[2] = len;
//    for (i = 0; i < len; i++)
//        frame[3 + i] = dat[i];

//    return (Motor_SendFrame(frame, (u8)(3 + len), dummy) != 0);
//}

u8 Motor_WriteReg(u8 reg, u8 len, u8 *dat)
{
    u8 frame[16];
    u8 i, crc;

    frame[0] = VFD_ADDR_WRITE;
    frame[1] = reg;
    frame[2] = len;
    for (i = 0; i < len; i++)
        frame[3 + i] = dat[i];

    crc = Motor_CRC8(frame, (u8)(3 + len));
    for (i = 0; i < 3 + len; i++)
    {
        S2BUF = frame[i];
        while (!(S2CON & 0x02));
        S2CON &= ~0x02;
    }
    S2BUF = crc;
    while (!(S2CON & 0x02));
    S2CON &= ~0x02;

    return 1;   /* 写命令 VFD 不回包，发完即成功，用读回验证 */
}

/**
 * @brief 读变频器寄存器
 */
u8 Motor_ReadReg(u8 reg, u8 len, u8 *dat)
{
    u8 frame[4], resp[32];
    u8 i, rlen;

    frame[0] = VFD_ADDR_READ;
    frame[1] = reg;
    frame[2] = len;

    rlen = Motor_SendFrame(frame, 3, resp);
    if (rlen == 0)
        return 0;

    /* resp 已是纯数据（Motor_SendFrame 跳过了长度字节），直接拷贝 */
    for (i = 0; i < rlen; i++)
        dat[i] = resp[i];

    return rlen;
}

/**
 * @brief 停机
 */
void Motor_Stop(void)
{
    u8 mode = MODE_STOP;
    Motor_WriteReg(REG_OPERATION_MODE, 1, &mode);
}

/**
 * @brief 以指定转速运行到目标位置（绝对位置模式）
 * @param speed_hz 运行速度 (Hz)
 * @param pos_deg  目标位置 (度)
 */

u8 Motor_RunToPos(float speed_hz, float pos_deg)
{
    u8 buf[8];

    Motor_FloatToLittle(buf + 0, speed_hz);   /* 50.0 -> 00 00 48 42 */
    Motor_FloatToLittle(buf + 4, pos_deg);    /* 281.0 -> 00 80 8C 43 */

    return Motor_WriteReg(REG_TARGET_SPEED, 8, buf);   /* C5 2C 08 8字节 CRC */
}

/**
 * @brief 读取当前速度
 * @return 当前速度 (Hz)，失败返回 0.0
 */
float Motor_GetSpeed(void)
{
    u8 buf[8];

    if (Motor_ReadReg(REG_CUR_SPEED, 8, buf) < 8)
        return 0.0;

    return Motor_LittleToFloat(buf + 0);
}

/**
 * @brief 读取当前位置
 * @return 当前位置 (度)，失败返回 0.0
 */
float Motor_GetPosition(void)
{
    u8 buf[8];

    if (Motor_ReadReg(REG_CUR_SPEED, 8, buf) < 8)
        return 0.0;

    return Motor_LittleToFloat(buf + 4);
}


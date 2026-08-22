/**
 * @file    Motor.c
 * @brief   卷闸门电机(VFD)驱动 - UART2 实现
 * @details 已确认：
 *          模式 7 = 位置模式
 *          写 0x0C 目标速度 + 写 0x10 目标位置
 *          读 0x30 当前位置（4 字节小端 float）
 */

#include "Motor.h"
#include "STC8G_H_Delay.h"
#include "SysTick.h"

/* ---- 异步读位置状态 ---- */
static u8  g_pos_act;
static u8  g_pos_phase;        /* 0=等排空，1=等应答 */
static u16 g_pos_tick;
static u16 g_last_write_tick;
static u16 g_pos_rx_cnt;
static u16 g_pos_rx_tick;

/**
 * @brief CRC8 校验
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

/**
 * @brief 小端字节序转 C51 float
 */
static float Motor_LittleToFloat(u8 *p)
{
    u32 bits;

    bits = ((u32)p[3] << 24) | ((u32)p[2] << 16) | ((u32)p[1] << 8) | p[0];
    return *((float *)&bits);
}

/**
 * @brief C51 float 转小端字节序
 */
static void Motor_FloatToLittle(u8 *p, float f)
{
    u32 bits = *((u32 *)&f);

    p[0] = (u8)(bits >>  0);
    p[1] = (u8)(bits >>  8);
    p[2] = (u8)(bits >> 16);
    p[3] = (u8)(bits >> 24);
}

/**
 * @brief 发送命令帧并等待应答
 */
static u8 Motor_SendFrame(u8 *frame, u8 len, u8 *resp)
{
    u8  i, crc, rx_crc;
    u16 timeout;
    u8  rx_len;

    COM2.RX_Cnt = 0;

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

    rx_crc = Motor_CRC8(RX2_Buffer, (u8)(rx_len + 1));
    if (rx_crc != RX2_Buffer[rx_len + 1])
    {
        COM2.RX_Cnt = 0;
        return 0;
    }

    for (i = 0; i < rx_len; i++)
        resp[i] = RX2_Buffer[1 + i];

    COM2.RX_Cnt = 0;
    return rx_len;
}

/**
 * @brief 写寄存器（发完即返回）
 */
static u8 Motor_WriteReg(u8 reg, u8 len, u8 *dat)
{
    u8 frame[16];
    u8 i, crc;

    g_pos_act = 0;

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

    g_last_write_tick = SysTick_GetTick();
    return 1;
}

/**
 * @brief 清空 UART2 接收残留
 */
static void Motor_DrainRx(void)
{
    delay_ms(30);
    COM2.RX_Cnt = 0;
}

/**
 * @brief 读寄存器（阻塞，含 CRC 校验）
 */
static u8 Motor_ReadReg(u8 reg, u8 len, u8 *dat)
{
    u8 frame[4], resp[32];
    u8 i, rlen;

    g_pos_act = 0;
    Motor_DrainRx();

    frame[0] = VFD_ADDR_READ;
    frame[1] = reg;
    frame[2] = len;

    rlen = Motor_SendFrame(frame, 3, resp);
    if (rlen == 0)
        return 0;

    if (rlen > len)
        rlen = len;

    for (i = 0; i < rlen; i++)
        dat[i] = resp[i];

    return rlen;
}

/**
 * @brief 设置控制模式
 */
static void Motor_SetMode(u8 mode)
{
    Motor_WriteReg(REG_OPERATION_MODE, 1, &mode);
}

/**
 * @brief 初始化 UART2
 */
void Motor_Init(void)
{
    COMx_InitDefine com;

    g_pos_act         = 0;
    g_pos_phase       = 0;
    g_last_write_tick = 0;
    g_pos_rx_cnt      = 0;
    g_pos_rx_tick     = 0;

    com.UART_Mode     = UART_8bit_BRTx;
    com.UART_BaudRate = 9600;
    com.UART_RxEnable = ENABLE;

    UART_Configuration(UART2, &com);

    /* P1.1 推挽输出 */
    P1M1 &= ~0x02;
    P1M0 |=  0x02;

    /* 强制 8 位模式 */
    S2CON &= ~0xC0;

    /* UART2 映射 P1.0/P1.1 */
    P_SW2 &= ~0x01;

    /* 使能 UART2 接收中断 */
    IE2 |= 0x01;
}

/**
 * @brief 停机
 */
void Motor_Stop(void)
{
    u8 z[4] = {0, 0, 0, 0};

    Motor_WriteReg(REG_TARGET_SPEED, 4, z);
    Motor_SetMode(MODE_STOP);
}

/**
 * @brief 点动启动（频率模式待确认，暂时不执行动作）
 */
void Motor_JogStart(u8 dir)
{
    /* 频率模式确认后在这里实现 */
    (void)dir;
}

/**
 * @brief 主循环每圈调用，推进点动（暂空）
 */
void Motor_JogPoll(void)
{
}

/**
 * @brief 位置模式：运行到目标位置
 */
u8 Motor_RunToPos(float speed_hz, float pos_deg)
{
    u8 buf[8];

    Motor_SetMode(MODE_POSITION);
    delay_ms(100);

    Motor_FloatToLittle(buf + 0, speed_hz);
    Motor_FloatToLittle(buf + 4, pos_deg);
    Motor_WriteReg(0x0C, 8, buf);
    delay_ms(100);
    Motor_WriteReg(0x0C, 8, buf);

    return 1;
}

/**
 * @brief 阻塞读当前位置
 */
u8 Motor_GetPosition(float *pos)
{
    u8 buf[4];

    if (Motor_ReadReg(REG_CUR_POSITION, 4, buf) < 4)
        return 0;

    if (pos)
        *pos = Motor_LittleToFloat(buf);

    return 1;
}

/**
 * @brief 启动异步读当前位置
 */
u8 Motor_AsyncReadPos(void)
{
    if (g_pos_act)
        return 0;

    g_pos_act     = 1;
    g_pos_phase   = 0;
    g_pos_tick    = SysTick_GetTick();
    g_pos_rx_cnt  = 0;
    g_pos_rx_tick = SysTick_GetTick();
    return 1;
}

/**
 * @brief 查询异步读是否进行中
 */
u8 Motor_AsyncBusy(void)
{
    return g_pos_act;
}

/**
 * @brief 主循环每圈调用，推进异步读位置
 */
u8 Motor_AsyncPollPos(float *pos)
{
    u8 frame[4], dat[4], crc, rx_crc;
    u8 i, rlen;
    u16 now;

    if (!g_pos_act)
        return 0;

    /* 阶段0：等写应答排空 + 线路安静后发读帧 */
    if (g_pos_phase == 0)
    {
        now = SysTick_GetTick();

        if ((u16)(now - g_pos_tick) < 5)
            return 0;
        if ((u16)(now - g_last_write_tick) < MOTOR_ASYNC_DRAIN_MS)
            return 0;

        if (COM2.RX_Cnt != g_pos_rx_cnt)
        {
            g_pos_rx_cnt  = COM2.RX_Cnt;
            g_pos_rx_tick = now;
        }
        if (COM2.RX_Cnt > 0 && (u16)(now - g_pos_rx_tick) < MOTOR_ASYNC_IDLE_MS)
            return 0;

        g_pos_phase   = 1;
        g_pos_rx_cnt  = 0;
        g_pos_rx_tick = now;
        COM2.RX_Cnt   = 0;

        frame[0] = VFD_ADDR_READ;
        frame[1] = REG_CUR_POSITION;
        frame[2] = 4;
        crc = Motor_CRC8(frame, 3);

        for (i = 0; i < 3; i++)
        {
            S2BUF = frame[i];
            while (!(S2CON & 0x02));
            S2CON &= ~0x02;
        }
        S2BUF = crc;
        while (!(S2CON & 0x02));
        S2CON &= ~0x02;

        g_pos_tick = SysTick_GetTick();
        return 0;
    }

    /* 阶段1：等应答收完 */
    if (COM2.RX_Cnt < 6)
    {
        now = SysTick_GetTick();

        if (COM2.RX_Cnt != g_pos_rx_cnt)
        {
            g_pos_rx_cnt  = COM2.RX_Cnt;
            g_pos_rx_tick = now;
        }
        if (COM2.RX_Cnt > 0 && (u16)(now - g_pos_rx_tick) >= MOTOR_ASYNC_IDLE_MS)
        {
            g_pos_act = 0;
            COM2.RX_Cnt = 0;
        }
        else if ((u16)(now - g_pos_tick) > MOTOR_ASYNC_RESP_TIMEOUT)
        {
            g_pos_act = 0;
            COM2.RX_Cnt = 0;
        }
        return 0;
    }

    rlen   = RX2_Buffer[0];
    rx_crc = Motor_CRC8(RX2_Buffer, (u8)(rlen + 1));

    if (rlen != 4 || rx_crc != RX2_Buffer[5])
    {
        g_pos_act = 0;
        COM2.RX_Cnt = 0;
        return 0;
    }

    for (i = 0; i < 4; i++)
        dat[i] = RX2_Buffer[1 + i];

    g_pos_act = 0;
    COM2.RX_Cnt = 0;

    if (pos)
        *pos = Motor_LittleToFloat(dat);

    return 1;
}

/**
 * @brief 读取设备地址（0x54，1 字节）
 * @param addr 输出设备地址
 * @return 1 成功，0 失败
 */
u8 Motor_GetDeviceAddr(u8 *addr)
{
    u8 buf;

    if (Motor_ReadReg(REG_DEVICE_ADDR, 1, &buf) != 1)
        return 0;

    if (addr)
        *addr = buf;

    return 1;
}
#include "Motor.h"
#include "STC8G_H_Delay.h"

/**
 * @brief CRC8 校验（多项式 0x31，初值 0xFF）
 * @param buf 数据指针
 * @param len 数据长度（字节）
 * @return CRC8 值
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
 * @brief 发送命令帧并等待应答
 * @param frame 命令帧数据（不含 CRC）
 * @param len   帧长度（字节）
 * @param resp  应答数据缓冲区
 * @return 应答数据长度，0 表示超时
 */
static u8 Motor_SendFrame(u8 *frame, u8 len, u8 *resp)
{
    u8 i, crc;
    u16 timeout;
    u8 rx_len;

    /* 计算并发送 CRC */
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

    /* 等第一个字节（长度） */
    timeout = 0;
    while (COM2.RX_Cnt == 0)
    {
        delay_ms(1);
        timeout++;
        if (timeout > MOTOR_RESP_TIMEOUT)
        {
            COM2.RX_Cnt = 0;
            return 0;
        }
    }

    rx_len = RX2_Buffer[0];

    /* 等剩余字节: rx_len 数据 + 1 CRC */
    timeout = 0;
    while (COM2.RX_Cnt < (u16)(rx_len + 2))
    {
        delay_ms(1);
        timeout++;
        if (timeout > MOTOR_RESP_TIMEOUT)
        {
            COM2.RX_Cnt = 0;
            return 0;
        }
    }

    /* 拷贝数据（跳过长度字节和末尾 CRC） */
    COM2.RX_Cnt = 0;
    for (i = 0; i < rx_len; i++)
        resp[i] = RX2_Buffer[1 + i];

    return rx_len;
}

/**
 * @brief 初始化电机驱动串口 (UART2, P1.0 RXD / P1.1 TXD, 115200)
 */
void Motor_Init(void)
{
    COMx_InitDefine com;

    com.UART_Mode     = UART_8bit_BRTx;
    //com.UART_BaudRate = 115200;
		com.UART_BaudRate = 9600;
		//com.UART_BaudRate = 19200;
		//com.UART_BaudRate = 38400;
		//com.UART_BaudRate = 57600;
    com.UART_RxEnable = ENABLE;

    UART_Configuration(UART2, &com);

    /* UART2 引脚映射: S2_S=0 → P1.0(RXD2) / P1.1(TXD2) */
    P_SW2 &= ~0x01;
	
	    /* 开启 UART2 接收中断 */
    IE2 |= 0x01;        /* ES2 = 1 */
}

/**
 * @brief 写变频器寄存器
 * @param reg 寄存器地址
 * @param len 数据长度（字节）
 * @param dat 数据指针
 * @return 1=成功, 0=失败
 */
u8 Motor_WriteReg(u8 reg, u8 len, u8 *dat)
{
    u8 frame[16];
    u8 dummy[4];
    u8 i;

    frame[0] = VFD_ADDR_WRITE;            // ← 写地址
    frame[1] = reg;
    frame[2] = len;
    for (i = 0; i < len; i++)
        frame[3 + i] = dat[i];

    return (Motor_SendFrame(frame, (u8)(3 + len), dummy) != 0xFF);
}

/**
 * @brief 读变频器寄存器
 * @param reg 寄存器地址
 * @param len 期望读取长度（字节）
 * @param dat 数据缓冲区
 * @return 实际读取长度，0 表示失败
 */
u8 Motor_ReadReg(u8 reg, u8 len, u8 *dat)
{
    u8 frame[4], resp[32];
    u8 i, rlen;

    /* 组装读命令帧: [设备地址|读] [寄存器地址] [长度] */
    frame[0] = VFD_ADDR_READ;
    frame[1] = reg;
    frame[2] = len;

    rlen = Motor_SendFrame(frame, 3, resp);
    if (rlen == 0)
        return 0;

    /* 应答格式: [长度] [数据...] [CRC]，跳过首字节长度 */
    for (i = 0; i < rlen; i++)
        dat[i] = resp[1 + i];

    return rlen;
}

/**
 * @brief 停机（切换到停机模式）
 */
void Motor_Stop(void)
{
    u8 mode = MODE_STOP;
    Motor_WriteReg(REG_OPERATION_MODE, 1, &mode);
}

/**
 * @brief 以指定转速运行到目标位置（绝对位置模式）
 * @param speed_hz 运行速度 (Hz)，如 50.0
 * @param pos_deg  目标位置 (度)，如 281.0
 */
void Motor_RunToPos(float speed_hz, float pos_deg)
{
    u8 buf[8];

    /* 小端序 float32 → 字节数组：前4字节速度，后4字节位置 */
    *((float *)(buf + 0)) = speed_hz;
    *((float *)(buf + 4)) = pos_deg;

    /* 连续写入 target_speed(0x2C)，长度为 8 字节 */
    Motor_WriteReg(REG_TARGET_SPEED, 8, buf);
}

/**
 * @brief 读取当前速度
 * @return 当前速度 (Hz)，失败返回 0.0
 */
float Motor_GetSpeed(void)
{
    u8 buf[4];
    if (Motor_ReadReg(REG_CUR_SPEED, 4, buf) < 4)
        return 0.0;
    return *((float *)buf);
}

/**
 * @brief 读取当前位置
 * @return 当前位置 (度)，失败返回 0.0
 */
float Motor_GetPosition(void)
{
    u8 buf[4];
    if (Motor_ReadReg(REG_CUR_POSITION, 4, buf) < 4)
        return 0.0;
    return *((float *)buf);
}
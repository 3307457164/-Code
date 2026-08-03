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

    /* 计算 CRC */
    crc = Motor_CRC8(frame, len);

    /* 直接操作寄存器发送，不使用 TX2_write2buff（避免阻塞死循环） */
    for (i = 0; i < len; i++)
    {
        S2BUF = frame[i];
        while (!(S2CON & 0x02));    /* 等待 TI2 */
        S2CON &= ~0x02;             /* 清除 TI2 */
    }
    S2BUF = crc;                    /* 发送 CRC */
    while (!(S2CON & 0x02));
    S2CON &= ~0x02;

    /* 等待应答 */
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

    /* 首字节为应答数据长度 */
    rx_len = RX2_Buffer[0];
    COM2.RX_Cnt = 0;

    /* 写命令应答：[长度][CRC8]，读命令应答：[长度][数据...][CRC8] */
    /* 把剩余数据（不含 CRC）拷入 resp */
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
    com.UART_BaudRate = 115200;
    com.UART_RxEnable = ENABLE;

    UART_Configuration(UART2, &com);

    /* UART2 引脚映射: S2_S=0 → P1.0(RXD2) / P1.1(TXD2) */
    P_SW2 &= ~0x01;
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
    u8 frame[4];
    u8 resp[32];
    u8 i, rx_len;

    frame[0] = VFD_ADDR_READ;
    frame[1] = reg;
    frame[2] = len;

    rx_len = Motor_SendFrame(frame, 3, resp);
    if (rx_len == 0)
        return 0;

    for (i = 0; i < rx_len; i++)
        dat[i] = resp[i];

    return rx_len;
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
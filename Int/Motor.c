/**
 * @file    Motor.c
 * @brief   卷闸门电机(VFD)驱动 - UART2 实现
 * @details 已确认：
 *          模式 7 = 位置模式
 *          写 0x0C 目标速度 + 写 0x10 目标位置
 *          读 0x30 当前位置（4 字节小端 float）
 */

#include "Motor.h"
#include "Debug.h"
#include "STC8G_H_Delay.h"
#include "SysTick.h"
#include <stdio.h>

extern u8 g_motor_rev;   /* 1=反向安装(左装) */

#define COMM_FAIL_PRINT_CNT 3   /* 连续通信失败多少次打一条日志 */
static u8 g_comm_fail_cnt;      /* 连续通信失败次数 */
static u8 g_motor_mode;

/**
 * @brief 通信结果统计：连续失败达到阈值打一条，成功即清零
 */
static void Motor_CommResult(u8 ok)
{
    if (!ok)
    {
        if (++g_comm_fail_cnt >= COMM_FAIL_PRINT_CNT)
        {
            g_comm_fail_cnt = 0;
            APP_LOG(printf("通信失败 连续%u次\r\n", (u16)COMM_FAIL_PRINT_CNT));
        }
    }
    else
    {
        g_comm_fail_cnt = 0;
    }
}

/**
 * @brief 按电机安装方向返回实际发送速度
 */
static float Motor_DirSpd(float spd)
{
    return g_motor_rev ? -spd : spd;
}

/* ---- 异步寄存器读取 ---- */
static u8  g_async_act;
static u8  g_async_phase;        /* 0=等排空，1=等应答 */
static u8  g_async_reg;
static u8  g_async_len;
static u8  g_telem_step;
static u16 g_async_tick;
static u16 g_last_write_tick;
static u16 g_async_rx_cnt;
static u16 g_async_rx_tick;

/* ---- 按键点动频率输出状态 ---- */
static u8  g_freq_jog_act;
static u8  g_freq_jog_phase;
static u16 g_freq_jog_tick;
static u8  g_freq_jog_buf[4];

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

    g_async_act = 0;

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

    g_async_act = 0;
    Motor_DrainRx();

    frame[0] = VFD_ADDR_READ;
    frame[1] = reg;
    frame[2] = len;

    rlen = Motor_SendFrame(frame, 3, resp);
    Motor_CommResult(rlen != 0);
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
    g_motor_mode = mode;
    Motor_WriteReg(REG_OPERATION_MODE, 1, &mode);
}

/**
 * @brief 初始化 UART2
 */
void Motor_Init(void)
{
    COMx_InitDefine com;

    g_async_act       = 0;
    g_async_phase     = 0;
    g_async_reg       = 0;
    g_async_len       = 0;
    g_last_write_tick = 0;
    g_async_rx_cnt    = 0;
    g_async_rx_tick   = 0;
    g_freq_jog_act    = 0;
    g_freq_jog_phase  = 0;
    g_freq_jog_tick   = 0;
    g_motor_mode      = MODE_POSITION;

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
    u8 buf[8];
    float cur = 0.0f;

    Motor_GetPosition(&cur);

    Motor_FloatToLittle(buf + 0, 0.0f);
    Motor_FloatToLittle(buf + 4, cur);

    Motor_WriteReg(REG_TARGET_SPEED, 8, buf);
    delay_ms(50);
    Motor_WriteReg(REG_TARGET_SPEED, 8, buf);
}

//}
/**
 * @brief 停到指定位置	
 */
void Motor_StopAt(float target_deg)
{
    u8 buf[8];

    Motor_FloatToLittle(buf + 0, 0.0f);
    Motor_FloatToLittle(buf + 4, target_deg);

    Motor_WriteReg(REG_TARGET_SPEED, 8, buf);
    delay_ms(50);
    Motor_WriteReg(REG_TARGET_SPEED, 8, buf);
}

/**
 * @brief 位置模式：运行到目标位置
 */
u8 Motor_RunToPos(float speed_hz, float pos_deg)
{
    u8 buf[8];

    Motor_SetMode(MODE_POSITION);
    delay_ms(50);

    Motor_FloatToLittle(buf + 0, Motor_DirSpd(speed_hz));
    Motor_FloatToLittle(buf + 4, pos_deg);
    Motor_WriteReg(0x0C, 8, buf);
    delay_ms(50);
    Motor_WriteReg(0x0C, 8, buf);

    return 1;
}

/**
 * @brief 中途更新目标：只写 0x0C，不重新设模式
 * @param speed_hz 新速度（开门为正，关门为负）
 * @param pos_deg  目标位置（保持原目标不变）
 */
void Motor_UpdateTarget(float speed_hz, float pos_deg)
{
    u8 buf[8];

    Motor_FloatToLittle(buf + 0, Motor_DirSpd(speed_hz));
    Motor_FloatToLittle(buf + 4, pos_deg);

    Motor_WriteReg(REG_TARGET_SPEED, 8, buf);
    delay_ms(50);
    Motor_WriteReg(REG_TARGET_SPEED, 8, buf);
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


/* Start one asynchronous register read. */
static u8 Motor_AsyncStart(u8 reg, u8 len)
{
    if (g_async_act || g_freq_jog_act)
        return 0;

    g_async_act     = 1;
    g_async_phase   = 0;
    g_async_reg     = reg;
    g_async_len     = len;
    g_async_tick    = SysTick_GetTick();
    g_async_rx_cnt  = 0;
    g_async_rx_tick = SysTick_GetTick();
    return 1;
}


/* Start asynchronous position read. */
u8 Motor_AsyncReadPos(void)
{
    return Motor_AsyncStart(REG_CUR_POSITION, 4);
}


/* Start asynchronous limit-status read. */
u8 Motor_AsyncReadStatus(void)
{
    return Motor_AsyncStart(REG_RUN_STATUS, 2);
}


/* Return nonzero while an asynchronous read is active. */
u8 Motor_AsyncBusy(void)
{
    return g_async_act;
}


/* Advance one asynchronous register read. */
static u8 Motor_AsyncPoll(u8 reg, u8 *dat)
{
    u8 frame[4], crc, rx_crc;
    u8 i, rlen;
    u16 now;

    if (!g_async_act || g_async_reg != reg)
        return 0;


    if (g_async_phase == 0)
    {
        now = SysTick_GetTick();

        if ((u16)(now - g_async_tick) < 5)
            return 0;
        if ((u16)(now - g_last_write_tick) < MOTOR_ASYNC_DRAIN_MS)
            return 0;

        if (COM2.RX_Cnt != g_async_rx_cnt)
        {
            g_async_rx_cnt  = COM2.RX_Cnt;
            g_async_rx_tick = now;
        }
        if (COM2.RX_Cnt > 0 && (u16)(now - g_async_rx_tick) < MOTOR_ASYNC_IDLE_MS)
            return 0;

        g_async_phase   = 1;
        g_async_rx_cnt  = 0;
        g_async_rx_tick = now;
        COM2.RX_Cnt     = 0;

        frame[0] = VFD_ADDR_READ;
        frame[1] = g_async_reg;
        frame[2] = g_async_len;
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

        g_async_tick = SysTick_GetTick();
        return 0;
    }


    if (COM2.RX_Cnt < (u16)(g_async_len + 2))
    {
        now = SysTick_GetTick();

        if (COM2.RX_Cnt != g_async_rx_cnt)
        {
            g_async_rx_cnt  = COM2.RX_Cnt;
            g_async_rx_tick = now;
        }
        if (COM2.RX_Cnt > 0 && (u16)(now - g_async_rx_tick) >= MOTOR_ASYNC_IDLE_MS)
        {
            g_async_act = 0;
            COM2.RX_Cnt = 0;
        }
        else if ((u16)(now - g_async_tick) >
                 ((g_async_reg == REG_RUN_STATUS) ?
                  MOTOR_STATUS_RESP_TIMEOUT : MOTOR_ASYNC_RESP_TIMEOUT))
        {
            g_async_act = 0;
            COM2.RX_Cnt = 0;
        }
        return 0;
    }

    rlen   = RX2_Buffer[0];
    rx_crc = Motor_CRC8(RX2_Buffer, (u8)(rlen + 1));

    if (rlen != g_async_len || rx_crc != RX2_Buffer[g_async_len + 1])
    {
        g_async_act = 0;
        COM2.RX_Cnt = 0;
        return 0;
    }

    for (i = 0; i < g_async_len; i++)
        dat[i] = RX2_Buffer[1 + i];

    g_async_act = 0;
    COM2.RX_Cnt = 0;
    return 1;
}


/* Complete an asynchronous position read. */
u8 Motor_AsyncPollPos(float *pos)
{
    u8 dat[4];

    if (!Motor_AsyncPoll(REG_CUR_POSITION, dat))
        return 0;

    if (pos)
        *pos = Motor_LittleToFloat(dat);

    return 1;
}


/* Complete an asynchronous limit-status read. */
u8 Motor_AsyncPollStatus(u16 *status)
{
    u8 dat[2];

    if (!Motor_AsyncPoll(REG_RUN_STATUS, dat))
        return 0;

    if (status)
        *status = (u16)dat[0] | ((u16)dat[1] << 8);

    return 1;
}

/**
 * @brief 启动一次诊断数据块读取
 * @note  先读 0x14~0x23，再单独读取 0x34 的 NTC 温度
 */
u8 Motor_AsyncReadTelemetry(void)
{
    g_telem_step = 0;
    return Motor_AsyncStart(REG_TELEM_START, REG_TELEM_LEN);
}

/**
 * @brief 完成一次诊断数据块读取
 * @param telem 输出数据，不能为空
 * @return 1=读取完成 0=仍在进行或读取失败
 */
u8 Motor_AsyncPollTelemetry(Motor_Telemetry_t *telem)
{
    u8 dat[REG_TELEM_LEN];
    u16 half;
    u16 exp;
    u32 bits;

    if (telem == 0)
        return 0;

    if (g_telem_step == 0)
    {
        if (!Motor_AsyncPoll(REG_TELEM_START, dat))
            return 0;

        telem->output_power = Motor_LittleToFloat(dat + 0);
        telem->iq           = Motor_LittleToFloat(dat + 4);
        telem->vbus         = Motor_LittleToFloat(dat + 12);

        if (!Motor_AsyncStart(REG_TELEM_TEMP, REG_TELEM_TEMP_LEN))
            return 0;
        g_telem_step = 1;
        return 0;
    }

    if (!Motor_AsyncPoll(REG_TELEM_TEMP, dat))
        return 0;

    half = (u16)dat[0] | ((u16)dat[1] << 8);
    exp = (u16)((half >> 10) & 0x1F);
    bits = ((u32)(half & 0x8000) << 16) |
           ((u32)(half & 0x03FF) << 13);

    if (exp == 0)
        bits = (u32)(half & 0x8000) << 16;
    else if (exp == 31)
        bits |= (u32)0xFF << 23;
    else
        bits |= (u32)(exp + 112) << 23;

    telem->ntc_temp = *((float *)&bits);
    g_telem_step = 0;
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

/**
 * @brief 频率模式运行函数
 * @param freq_hz 速度
 */
void Motor_RunFreq(float freq_hz)
{
    u8 mode = MODE_FREQ;   /* 频率模式 */
    u8 buf[4];

    TRACE_LOG(debug_trace2('M', '+'));
    g_motor_mode = MODE_FREQ;
    /* 切到频率模式 */
    Motor_WriteReg(0x02, 1, &mode);
    delay_ms(50);
    Motor_WriteReg(0x02, 1, &mode);
    delay_ms(50);

    /* 写目标频率到 0x04 */
    Motor_FloatToLittle(buf, Motor_DirSpd(freq_hz));
    Motor_WriteReg(0x04, 4, buf);
    delay_ms(50);
    Motor_WriteReg(0x04, 4, buf);
    delay_ms(50);
}

/**
 * @brief Start non-blocking frequency jog.
 */
void Motor_FreqJogStart(float freq_hz)
{
    g_async_act = 0;
    g_async_phase = 0;
    g_motor_mode = MODE_FREQ;
    g_freq_jog_act = 1;
    g_freq_jog_phase = 0;
    g_freq_jog_tick = SysTick_GetTick();
    Motor_FloatToLittle(g_freq_jog_buf, Motor_DirSpd(freq_hz));
}

/**
 * @brief Cancel pending frequency jog commands.
 */
void Motor_FreqJogCancel(void)
{
    g_freq_jog_act = 0;
    g_freq_jog_phase = 0;
}

/**
 * @brief Advance non-blocking frequency jog commands.
 */
void Motor_FreqJogPoll(void)
{
    u8 mode = MODE_FREQ;
    u16 now;

    if (!g_freq_jog_act)
        return;

    now = SysTick_GetTick();
    if ((u16)(now - g_freq_jog_tick) < 40u)
        return;

    switch (g_freq_jog_phase)
    {
    case 0:
        Motor_WriteReg(REG_OPERATION_MODE, 1, &mode);
        g_freq_jog_phase = 1;
        break;

    case 1:
        Motor_WriteReg(REG_OPERATION_MODE, 1, &mode);
        g_freq_jog_phase = 2;
        break;

    case 2:
        Motor_WriteReg(0x04, 4, g_freq_jog_buf);
        g_freq_jog_phase = 3;
        break;

    default:
        Motor_WriteReg(0x04, 4, g_freq_jog_buf);
        g_freq_jog_act = 0;
        g_freq_jog_phase = 0;
        break;
    }

    g_freq_jog_tick = SysTick_GetTick();
}
/**
 * @brief 频率模式停止函数
 * @param freq_hz 速度
 */
void Motor_StopFreq(void)
{
    u8 zero[4];

    TRACE_LOG(debug_trace2('M', '-'));
    /* 只把频率写 0，不切模式 0，让 VFD 自己抱闸 */
    Motor_FloatToLittle(zero, 0.0f);
    Motor_WriteReg(0x04, 4, zero);
    delay_ms(50);
    Motor_WriteReg(0x04, 4, zero);
    delay_ms(50);
}

/**
 * @brief Stop the motor using its most recently selected control mode.
 */
void Motor_EmergencyStop(void)
{
    Motor_FreqJogCancel();

    if (g_motor_mode == MODE_FREQ)
    {
        Motor_StopFreq();
        return;
    }

    Motor_Stop();
}

/**
 * @brief 读取 VFD 运行状态寄存器 0x00
 * @param status 输出：2 字节小端拼成的状态值
 * @return 1=成功 0=失败
 */
u8 Motor_GetRunStatus(u16 *status)
{
    u8 buf[2];

    if (Motor_ReadReg(REG_RUN_STATUS, 2, buf) < 2)
        return 0;

    if (status)
        *status = (u16)buf[0] | ((u16)buf[1] << 8);

    return 1;
}

/**
 * @brief 读 VFD 内部目标角度(0x10)
 * @return 成功返回角度(0~360)，失败返回 -1
 */
float Motor_GetVfdTargetPos(void)
{
    u8 dat[4];

    if (Motor_ReadReg(REG_TARGET_POSITION, 4, dat) != 4)
        return -1.0f;

    return Motor_LittleToFloat(dat);
}

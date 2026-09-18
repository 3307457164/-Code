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

/* ---- 异步读位置状态 ---- */
static u16 g_dbg_posfail;      /* 读位置失败日志节流计数 */
static u8  g_pos_act;
static u8  g_pos_phase;        /* 0=等排空，1=等应答 */
static u16 g_pos_tick;
static u16 g_last_write_tick;
static u16 g_pos_rx_cnt;
static u16 g_pos_rx_tick;

/* ---- 点动状态（位置模式 ±360°） ---- */
static u8  g_jog_act;      /* 1=点动进行中 */
static u8  g_jog_phase;    /* 0=设模式 1=写目标 2=重发目标 */
static u8  g_jog_dir;      /* MOTOR_JOG_UP/DN */
static u16 g_jog_tick;
static u8  g_jog_buf[8];   /* 速度+位置 8 字节 */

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

    /* 调试：记录所有"速度+目标位置"成对写入(0x0C~0x13)，用于定位运行中目标被改写 */
    if (reg == REG_TARGET_SPEED && len == 8)
    {
        float dbg_spd = Motor_LittleToFloat(dat);
        float dbg_pos = Motor_LittleToFloat(dat + 4);
        u16   dbg_s10, dbg_p10;

        dbg_s10 = (u16)((dbg_spd < 0.0f ? -dbg_spd : dbg_spd) * 10.0f + 0.5f);
        dbg_p10 = (u16)((dbg_pos < 0.0f ? -dbg_pos : dbg_pos) * 10.0f + 0.5f);
        APP_LOG(printf("写目标 速度=%s%u.%u 位置=%u.%u\r\n",
               (dbg_spd < 0.0f) ? "-" : "",
               (u16)(dbg_s10 / 10u), (u16)(dbg_s10 % 10u),
               (u16)(dbg_p10 / 10u), (u16)(dbg_p10 % 10u)));
    }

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
		
		g_jog_act   = 0;
    g_jog_phase = 0;
    g_jog_dir   = 0;
    g_jog_tick  = 0;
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
 * @brief 点动启动（频率模式待确认，暂时用位置模式代替）
 */
void Motor_JogStart(u8 dir)
{
    g_jog_act   = 0;
    g_jog_phase = 0;

    if (dir == MOTOR_JOG_STOP)
    {
        Motor_Stop();
        return;
    }

    g_jog_dir  = dir;
    g_jog_tick = SysTick_GetTick();
    g_jog_act  = 1;
}

/**
 * @brief 主循环每圈调用，推进点动（暂时用的位置模式）
 */
void Motor_JogPoll(void)
{
    float spd, cur;

    if (!g_jog_act)
        return;

    switch (g_jog_phase)
    {
    case 0:
        Motor_SetMode(MODE_POSITION);
        g_jog_tick  = SysTick_GetTick();
        g_jog_phase = 1;
        break;

    case 1:
        if ((u16)(SysTick_GetTick() - g_jog_tick) < 50)
            break;

        spd = (g_jog_dir == MOTOR_JOG_UP) ? 50.0f : -50.0f;
        if (g_motor_rev)
            spd = -spd;   /* 反向安装：方向镜像 */

        if (!Motor_GetPosition(&cur))
            cur = 0.0f;

        Motor_FloatToLittle(g_jog_buf + 0, spd);
        Motor_FloatToLittle(g_jog_buf + 4, (spd > 0.0f) ?
                            (cur + 360.0f) : (cur - 360.0f));

        Motor_WriteReg(REG_TARGET_SPEED, 8, g_jog_buf);
        g_jog_tick  = SysTick_GetTick();
        g_jog_phase = 2;
        break;

    case 2:
        if ((u16)(SysTick_GetTick() - g_jog_tick) < 100)
            break;

        Motor_WriteReg(REG_TARGET_SPEED, 8, g_jog_buf);
        g_jog_act   = 0;
        g_jog_phase = 0;
        break;
    }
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
            g_dbg_posfail++;
            if (g_dbg_posfail <= 5 || (g_dbg_posfail % 20) == 0)
                APP_LOG(printf("读位置失败:残帧 收%u字节 第%u次\r\n", (u16)COM2.RX_Cnt, (u16)g_dbg_posfail));
            g_pos_act = 0;
            COM2.RX_Cnt = 0;
        }
        else if ((u16)(now - g_pos_tick) > MOTOR_ASYNC_RESP_TIMEOUT)
        {
            g_dbg_posfail++;
            if (g_dbg_posfail <= 5 || (g_dbg_posfail % 20) == 0)
                APP_LOG(printf("读位置失败:无应答 第%u次\r\n", (u16)g_dbg_posfail));
            g_pos_act = 0;
            COM2.RX_Cnt = 0;
        }
        return 0;
    }

    rlen   = RX2_Buffer[0];
    rx_crc = Motor_CRC8(RX2_Buffer, (u8)(rlen + 1));

    if (rlen != 4 || rx_crc != RX2_Buffer[5])
    {
        g_dbg_posfail++;
        if (g_dbg_posfail <= 5 || (g_dbg_posfail % 20) == 0)
            APP_LOG(printf("读位置失败:校验错 rlen=%u 收%u字节 第%u次\r\n",
                   (u16)rlen, (u16)COM2.RX_Cnt, (u16)g_dbg_posfail));
        g_pos_act = 0;
        COM2.RX_Cnt = 0;
        return 0;
    }

    for (i = 0; i < 4; i++)
        dat[i] = RX2_Buffer[1 + i];

    g_pos_act = 0;
    COM2.RX_Cnt = 0;
    g_dbg_posfail = 0;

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

/**
 * @brief 频率模式运行函数
 * @param freq_hz 速度
 */
void Motor_RunFreq(float freq_hz)
{
    u8 mode = MODE_FREQ;   /* 频率模式 */
    u8 buf[4];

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
 * @brief 频率模式停止函数
 * @param freq_hz 速度
 */
void Motor_StopFreq(void)
{
    u8 zero[4];

    /* 只把频率写 0，不切模式 0，让 VFD 自己抱闸 */
    Motor_FloatToLittle(zero, 0.0f);
    Motor_WriteReg(0x04, 4, zero);
    delay_ms(50);
    Motor_WriteReg(0x04, 4, zero);
    delay_ms(50);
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

void Test_DumpVfdCfg(void)
{
    static const u8 addrs[] = {0x5E,0x6A,0x6C,0x6E,0x70,0x72,0x74,0x76,0x77,
                               0x8E,0x90,0x92,0x94,0x98,0x99,0x9A,0x9C,0xA0};
    static const u8 lens[]  = {0x02,0x02,0x02,0x02,0x02,0x02,0x01,0x02,0x01,
                               0x02,0x02,0x02,0x02,0x01,0x01,0x02,0x02,0x01};
    u8 i, n, dat[2];
    u16 raw;

    n = sizeof(addrs);
    for (i = 0; i < n; i++)
    {
        if (Motor_ReadReg(addrs[i], lens[i], dat) == lens[i])
        {
            if (lens[i] == 1)
                APP_LOG(printf("R%02X=0x%02X\r\n", (u16)addrs[i], (u16)dat[0]));
            else
            {
                raw = (u16)dat[0] | ((u16)dat[1] << 8);
                APP_LOG(printf("R%02X=0x%04X\r\n", (u16)addrs[i], (u16)raw));
            }
        }
        else
            APP_LOG(printf("R%02X=FAIL\r\n", (u16)addrs[i]));
    }
}

/**
 * @brief 测试：写额定功率 500W / 额定电流 4A，并读回校验
 *        注意：RAM 写入，VFD 断电不保存
 */
void Test_WriteMotorRated(void)
{
    u8  dat[2];
    u8  wait, i;
    u16 raw;

    /* 先切停机模式(0x02=0)，运行态会拒写参数 */
    dat[0] = 0;
    Motor_WriteReg(0x02, 1, dat);
    for (i = 0; i < 4; i++) delay_ms(250);      /* 约 1 秒 */

    /* 写 0x6A 额定功率 = 500W（float16 0x5FD0，小端 D0 5F） */
    dat[0] = 0xD0;
    dat[1] = 0x5F;
    Motor_WriteReg(0x6A, 2, dat);
    for (i = 0; i < 2; i++) delay_ms(250);
    Motor_WriteReg(0x6A, 2, dat);               /* 驱动忙时第一次可能丢，补发一次 */

    wait = 0;
    while (wait < 5)
    {
        for (i = 0; i < 4; i++) delay_ms(250);  /* 每秒读一次 */
        wait++;
        if (Motor_ReadReg(0x6A, 2, dat) == 2)
        {
            raw = (u16)dat[0] | ((u16)dat[1] << 8);
            APP_LOG(printf("power[%u] raw=0x%04X (expect 0x5FD0=500W)\r\n", (u16)wait, (u16)raw));
            if (raw == 0x5FD0)
                break;
        }
        else
            APP_LOG(printf("power[%u] FAIL\r\n", (u16)wait));
    }

    /* 写 0x6E 额定电流 = 4.0A（float16 0x4400，小端 00 44） */
    dat[0] = 0x00;
    dat[1] = 0x44;
    Motor_WriteReg(0x6E, 2, dat);
    for (i = 0; i < 2; i++) delay_ms(250);
    Motor_WriteReg(0x6E, 2, dat);

    wait = 0;
    while (wait < 5)
    {
        for (i = 0; i < 4; i++) delay_ms(250);
        wait++;
        if (Motor_ReadReg(0x6E, 2, dat) == 2)
        {
            raw = (u16)dat[0] | ((u16)dat[1] << 8);
            APP_LOG(printf("current[%u] raw=0x%04X (expect 0x4400=4.0A)\r\n", (u16)wait, (u16)raw));
            if (raw == 0x4400)
                break;
        }
        else
            APP_LOG(printf("current[%u] FAIL\r\n", (u16)wait));
    }
}
/**
 * @file    Motor.c
 * @brief   卷闸门电机(VFD)驱动 - UART2 通信实现
 * @details 协议要点（以实测可驱动电机的外包固件为准）：
 *          - 写帧: [0xC5][reg][len][data...][CRC8]，应答 [len][CRC8]
 *          - 读帧: [0xC4][reg][len][CRC8]，应答 [len][data...][CRC8]
 *          - CRC8: 多项式 0x31，初值 0xFF，左移
 *          - 多字节数据: float32 小端序（低字节在前）
 *          - 让电机转的命令序列: 模式 7(默认) + 写 0x04 速度 + 写 0x0C 目标(速度+位置)，目标连发两次
 *          - 写命令不回包等待，发完即成功；读命令才等应答
 */

#include "Motor.h"
#include "STC8G_H_Delay.h"
#include "SysTick.h"

/* ---- 异步读状态：主循环协作式，不阻塞 ----
 * 阶段0：等 5ms 基本节奏 + 写应答排空(15ms) + 线路安静(40ms) -> 发读帧 -> 每圈查 RX_Cnt，
 * 收完做 CRC 校验再解析。首字节后 40ms 断流=垃圾帧快速放弃；整读无应答 1s 超时。 */
static u8  g_async_act;
static u8  g_async_reg;
static u8  g_async_len;
static u8  g_async_phase;      /* 0=等排空 1=已发送等在收 */
static u16 g_async_tick;
static u16 g_last_write_tick;   /* 最近一次写命令帧发完的时刻(SysTick)，供异步读排空判断 */
static u16 g_async_rx_cnt;     /* 最近见到的 RX_Cnt（阶段0排空/阶段1空闲超时共用） */
static u16 g_async_rx_tick;    /* RX_Cnt 最近一次变化时刻 */

/* ---- 非阻塞点动状态：事件里只记方向，主循环每圈 Motor_JogPoll() 推进 ----
 * 命令序列与阻塞版 Motor_Jog 实测一致（模式7 -> 0x04速度 -> 0x0C目标连发两次），
 * 各步之间用 SysTick 计时（不再 delay_ms 阻塞主循环），
 * 目标位置用最近一次读到的位置缓存 g_last_pos（不再现场阻塞读）。 */
static u8  g_jog_act;      /* 点动序列进行中 */
static u8  g_jog_phase;    /* 0=发模式 1=等后写速度 2=等后写目标 3=等后重发目标 */
static u8  g_jog_dir;      /* MOTOR_JOG_UP/DN/STOP */
static u16 g_jog_tick;     /* 当前步开始时刻 */
static u8  g_jog_buf[8];   /* 目标帧(速度+位置)缓冲，重发用 */
static float g_last_pos;        /* 最近一次成功读到的位置缓存（点动目标用） */
static u8    g_last_pos_valid;  /* 1=位置缓存有效 */

/**
 * @brief CRC8 校验（多项式 0x31，初值 0xFF，左移）
 * @param buf 数据缓冲区
 * @param len 数据长度（字节）
 * @return CRC8 校验值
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
 * @brief 小端字节序 → C51 float
 * @param p 4 字节小端数据缓冲区
 * @return 解析出的 float 值
 */
static float Motor_LittleToFloat(u8 *p)
{
    u32 bits;
    bits = ((u32)p[3] << 24) | ((u32)p[2] << 16) | ((u32)p[1] << 8) | p[0];
    return *((float *)&bits);
}

/**
 * @brief C51 float → 小端字节序
 * @param p 输出缓冲区（4 字节）
 * @param f 待转换的 float 值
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
 * @brief 发送命令帧并等待应答（含 CRC 校验）
 * @param frame 命令帧数据（不含 CRC）
 * @param len   帧长度（字节）
 * @param resp  应答数据缓冲区（仅数据部分，不含长度字节和 CRC）
 * @return 应答数据长度（字节），0 表示超时或 CRC 错误
 * @note  只用于读命令；写命令走 Motor_WriteReg 不等待应答
 */
static u8 Motor_SendFrame(u8 *frame, u8 len, u8 *resp)
{
    u8 i, crc, rx_crc;
    u16 timeout;
    u8 rx_len;

    COM2.RX_Cnt = 0;                       /* 清接收计数，从头收 */

    /* 发送帧 + CRC */
    crc = Motor_CRC8(frame, len);
    for (i = 0; i < len; i++)
    {
        S2BUF = frame[i];
        while (!(S2CON & 0x02));           /* 等发送缓冲空 */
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
            return 0;                      /* 超时：无应答 */
        }
    }

    rx_len = RX2_Buffer[0];                /* 应答数据长度 */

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
        return 0;                          /* CRC 错误 */
    }

    /* 拷贝数据（跳过长度字节） */
    for (i = 0; i < rx_len; i++)
        resp[i] = RX2_Buffer[1 + i];

    COM2.RX_Cnt = 0;
    return rx_len;
}

/**
 * @brief 初始化电机驱动串口 (UART2, P1.0 RXD / P1.1 TXD, 9600)
 * @note  STC8H 复位后 P1 口默认高阻输入，必须把 P1.1 配成推挽输出；
 *        STC8G 库配置 UART2 漏清 SM1_2 位，需强制 8 位模式。
 */
void Motor_Init(void)
{
    COMx_InitDefine com;

    com.UART_Mode     = UART_8bit_BRTx;
    com.UART_BaudRate = 9600;
    com.UART_RxEnable = ENABLE;

    UART_Configuration(UART2, &com);

    /* 1. P1.1 配成推挽输出（STC8H 复位后 P1 默认高阻！） */
    P1M1 &= ~0x02;
    P1M0 |=  0x02;

    /* 2. 强制 8 位模式（STC8G 库漏清了 SM1_2） */
    S2CON &= ~0xC0;     /* 清 SM0_2 + SM1_2，保留 REN_2 接收使能 */

    /* 3. UART2 引脚映射 P1.0/P1.1 */
    P_SW2 &= ~0x01;

    /* 4. 开启 UART2 接收中断 */
    IE2 |= 0x01;

    /* 5. 异步读状态显式清零（大模式 xdata 不自动初始化） */
    g_async_act   = 0;
    g_async_phase = 0;
    g_last_write_tick = 0;
    g_async_rx_cnt   = 0;
    g_async_rx_tick  = 0;
    g_jog_act     = 0;
    g_jog_phase   = 0;
    g_last_pos    = 0.0f;
    g_last_pos_valid = 0;
}

/**
 * @brief 清空 UART2 接收残留，防止上一次写应答污染本次命令
 * @note  只读命令前调用；等 VFD 把上次应答发完再清
 */
static void Motor_DrainRx(void)
{
    delay_ms(30);              /* 等 VFD 把应答发完（9600bps 最长 ~23ms） */
    COM2.RX_Cnt = 0;           /* 丢弃残留字节 */
}

/**
 * @brief 写变频器寄存器（无延时版）
 * @param reg 寄存器地址
 * @param len 数据长度（字节）
 * @param dat 待写入数据缓冲区
 * @return 1 表示已发出（VFD 不回包等待，发完即成功）
 * @note  写命令不回包等待：发完即成功，不再 DrainRx（省 30ms/次）；
 *        上次写应答由下一次读命令前的 DrainRx 清掉
 */
u8 Motor_WriteReg(u8 reg, u8 len, u8 *dat)
{
    u8 frame[16];
    u8 i, crc;

    g_async_act = 0;               /* 取消未完成的异步读 */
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

    g_last_write_tick = SysTick_GetTick();   /* 记下写帧发完时刻：异步读据此等写应答排空 */
    return 1;   /* 发完即成功；下一次读命令前的 DrainRx 会吃掉应答 */
}

/**
 * @brief 读变频器寄存器（含超时和 CRC 校验）
 * @param reg 寄存器地址
 * @param len 期望读取长度（字节）
 * @param dat 输出数据缓冲区
 * @return 实际读到的数据长度（字节），0 表示超时或 CRC 错误
 * @note  读之前先 DrainRx 清掉上一次写的应答残留
 */
u8 Motor_ReadReg(u8 reg, u8 len, u8 *dat)
{
    u8 frame[4], resp[32];
    u8 i, rlen;

    g_async_act = 0;               /* 取消未完成的异步读 */
    Motor_DrainRx();

    frame[0] = VFD_ADDR_READ;
    frame[1] = reg;
    frame[2] = len;

    rlen = Motor_SendFrame(frame, 3, resp);
    if (rlen == 0)
        return 0;

    /* 最多拷贝调用方请求的长度，防止 VFD 返回整块数据时越界 */
    if (rlen > len)
        rlen = len;

    for (i = 0; i < rlen; i++)
        dat[i] = resp[i];

    return rlen;
}

/**
 * @brief 设置控制模式
 * @param mode 模式值：MODE_STOP(0) / MODE_VF_MANUAL(7)
 */
void Motor_SetMode(u8 mode)
{
    Motor_WriteReg(REG_OPERATION_MODE, 1, &mode);
}

/**
 * @brief 停机（无延时版）
 * @note  模式 0 在本 VFD 上不可靠；外包固件停机 = 写 0x04 速度 0 + 0x0C 目标速度 0，连发两次
 */
void Motor_Stop(void)
{
    u8 z[8] = {0,0,0,0,0,0,0,0};

    Motor_WriteReg(REG_SPEED_CMD, 4, z);   /* 0x04 速度=0 */
    Motor_WriteReg(REG_TARGET, 8, z);      /* 0x0C 目标(速度0+位置0) */
    Motor_WriteReg(REG_TARGET, 8, z);      /* 连发两次 */
    Motor_SetMode(MODE_VF_MANUAL);         /* 停在模式7待机 */
}

/**
 * @brief 点动：持续正转/反转/停（编辑界面长按点动用）
 * @param dir MOTOR_JOG_STOP=停 / MOTOR_JOG_UP=正转 / MOTOR_JOG_DN=反转
 * @note  命令序列与实测可驱动电机的序列一致（模式7 + 0x04速度 + 0x0C目标，
 *        各步之间 100ms 延时，见 git 554ef58 电机打通）。
 *        目标位置必须写"当前位置±增量"，写 0 会被 VFD 当作已到位，电机不动。
 *        点动速度默认 10Hz，方向正负上机实测后调整。
 */
void Motor_Jog(u8 dir)
{
    u8 buf[8];
    float spd, cur = 0.0f, target;

    if (dir == MOTOR_JOG_UP)
        printf("JOG d=1\r\n");
    else if (dir == MOTOR_JOG_DN)
        printf("JOG d=2\r\n");
    else
        printf("JOG d=0\r\n");

    if (dir == MOTOR_JOG_UP)
        spd = 10.0f;
    else if (dir == MOTOR_JOG_DN)
        spd = -10.0f;
    else
        spd = 0.0f;

    Motor_SetMode(MODE_VF_MANUAL);
    delay_ms(50);

    Motor_FloatToLittle(buf + 0, spd);
    Motor_WriteReg(REG_SPEED_CMD, 4, buf);
    delay_ms(50);

    /* 目标位置=当前位置±360°，保证按住期间持续转（不够远可调大） */
    if (dir == MOTOR_JOG_UP || dir == MOTOR_JOG_DN)
    {
        Motor_GetPosition(&cur);
        target = (dir == MOTOR_JOG_UP) ? (cur + 360.0f) : (cur - 360.0f);
    }
    else
    {
        target = 0.0f;
    }

    Motor_FloatToLittle(buf + 0, spd);
    Motor_FloatToLittle(buf + 4, target);
    Motor_WriteReg(REG_TARGET, 8, buf);
    delay_ms(100);
    Motor_WriteReg(REG_TARGET, 8, buf);
}

/**
 * @brief 非阻塞点动：按下/松开只记方向，命令由主循环 Motor_JogPoll() 分步发出
 * @param dir MOTOR_JOG_STOP=停 / MOTOR_JOG_UP=正转 / MOTOR_JOG_DN=反转
 * @note  事件里零阻塞（写帧发完即返回），动画不卡帧。
 *        停：直接 Motor_Stop() 连发 4 个写帧（立即停）。
 *        转：模式7 -> 等50ms -> 0x04速度 -> 等50ms -> 0x0C目标 -> 等100ms -> 重发目标；
 *        目标=位置缓存±360°，保证按住期间持续转（与阻塞版语义一致）。
 */
void Motor_JogStart(u8 dir)
{
    g_jog_act = 0;                       /* 先取消未完成的旧序列 */
    if (dir == MOTOR_JOG_STOP)
    {
        Motor_Stop();                    /* 停：立即停，不等分步 */
        return;
    }
    g_jog_dir   = dir;
    g_jog_phase = 0;
    g_jog_tick  = SysTick_GetTick();
    g_jog_act   = 1;
}

/**
 * @brief 主循环每圈调用：推进非阻塞点动序列（写命令不回包等待，无阻塞点）
 */
void Motor_JogPoll(void)
{
    float spd;

    if (!g_jog_act)
        return;

    switch (g_jog_phase)
    {
    case 0:                              /* 模式回 7（手动V/F） */
        Motor_SetMode(MODE_VF_MANUAL);
        g_jog_tick  = SysTick_GetTick();
        g_jog_phase = 1;
        break;
    case 1:                              /* 等 50ms 后写速度 */
        if ((u16)(SysTick_GetTick() - g_jog_tick) < 50)
            break;
        spd = (g_jog_dir == MOTOR_JOG_UP) ? 10.0f : -10.0f;
        Motor_FloatToLittle(g_jog_buf + 0, spd);
        Motor_WriteReg(REG_SPEED_CMD, 4, g_jog_buf);
        g_jog_tick  = SysTick_GetTick();
        g_jog_phase = 2;
        break;
    case 2:                              /* 等 50ms 后写目标（速度+位置） */
        if ((u16)(SysTick_GetTick() - g_jog_tick) < 50)
            break;
        if (g_last_pos_valid)
            Motor_FloatToLittle(g_jog_buf + 4, (g_jog_dir == MOTOR_JOG_UP) ?
                                (g_last_pos + 360.0f) : (g_last_pos - 360.0f));
        else
            Motor_FloatToLittle(g_jog_buf + 4, (g_jog_dir == MOTOR_JOG_UP) ?
                                360.0f : -360.0f);     /* 没读过位置：尽力往目标方向跑 */
        Motor_WriteReg(REG_TARGET, 8, g_jog_buf);
        g_jog_tick  = SysTick_GetTick();
        g_jog_phase = 3;
        break;
    case 3:                              /* 等 100ms 后重发目标（实测需连发两次） */
        if ((u16)(SysTick_GetTick() - g_jog_tick) < 100)
            break;
        Motor_WriteReg(REG_TARGET, 8, g_jog_buf);
        g_jog_act   = 0;
        g_jog_phase = 0;
        break;
    }
}

/**
 * @brief 以指定速度运行到目标位置
 * @param speed_hz 运行速度 (Hz)，建议先小值(10)验证，再调到 50
 * @param pos_deg  目标位置 (度)，建议为当前位置 ±30 以内
 * @return 1 表示命令已发出
 * @note 实测可驱动的命令序列（来自能转的外包固件）：
 *       1) 模式回 7（手动V/F，VFD 默认值）
 *       2) 写 0x04 速度指令 (float32)
 *       3) 写 0x0C 目标 8 字节（速度+位置），连发两次
 *       各步之间延时 100ms 等待 VFD 处理。
 */
u8 Motor_RunToPos(float speed_hz, float pos_deg)
{
    u8 buf[8];

    /* 1) 控制模式回 7（手动V/F） */
    Motor_SetMode(MODE_VF_MANUAL);
    delay_ms(100);

    /* 2) 速度指令：写 0x04 */
    Motor_FloatToLittle(buf + 0, speed_hz);
    Motor_WriteReg(REG_SPEED_CMD, 4, buf);
    delay_ms(100);

    /* 3) 目标：写 0x0C 连续 8 字节（速度+位置），连发两次 */
    Motor_FloatToLittle(buf + 0, speed_hz);
    Motor_FloatToLittle(buf + 4, pos_deg);
    Motor_WriteReg(REG_TARGET, 8, buf);
    delay_ms(100);
    Motor_WriteReg(REG_TARGET, 8, buf);

    return 1;
}

/**
 * @brief 读取当前位置（外包固件同款读法）
 * @param pos 输出当前位置（度）
 * @return 1:获取成功 0:失败
 * @note  外包固件唯一读 = C4 20 16（0x20 读 22 字节），
 *        位置 = 块内第 17~20 字节（data[16..19]）小端 float。
 *        0x1C 不是速度/位置寄存器，勿用。
 */
u8 Motor_GetPosition(float *pos)
{
    u8 buf[22];

    if (Motor_ReadReg(REG_CUR_POSITION, 22, buf) < 22)
        return 0;
    if (pos)
        *pos = Motor_LittleToFloat(buf + 16);
    g_last_pos        = Motor_LittleToFloat(buf + 16);
    g_last_pos_valid  = 1;
    return 1;
}

/**
 * @brief 一次读当前位置+速度（一次 0x20 读 22 字节，省一次 30ms DrainRx）
 * @param pos 输出当前位置（度，每 22.5° 回零的原始值）
 * @param spd 输出当前速度 (Hz)
 * @return 1:成功 0:失败
 */
u8 Motor_GetPosSpeed(float *pos, float *spd)
{
    u8 buf[22];

    if (Motor_ReadReg(REG_CUR_POSITION, 22, buf) < 22)
        return 0;
    if (pos)
        *pos = Motor_LittleToFloat(buf + VFD_BLOCK_POS_OFF);
    if (spd)
        *spd = Motor_LittleToFloat(buf + VFD_BLOCK_SPEED_OFF);
    g_last_pos        = Motor_LittleToFloat(buf + VFD_BLOCK_POS_OFF);
    g_last_pos_valid  = 1;
    return 1;
}
/**
 * @brief 启动一次异步读（非阻塞，主循环协作式）
 * @param reg 寄存器地址
 * @param len 期望数据长度
 * @return 1:已启动 0:上一次还没完成
 * @note  与阻塞版 Motor_ReadReg 互斥：阻塞读会先取消未完成的异步读
 */
u8 Motor_AsyncRead(u8 reg, u8 len)
{
    if (g_async_act)
        return 0;
    g_async_act   = 1;
    g_async_reg   = reg;
    g_async_len   = len;
    g_async_phase = 0;
    g_async_tick  = SysTick_GetTick();
    g_async_rx_cnt   = 0;
    g_async_rx_tick  = SysTick_GetTick();
    return 1;
}

/**
 * @brief 主循环每圈调用：推进异步读，收完并校验通过返回 1
 * @param dat 输出数据缓冲（g_async_len 字节）
 * @return 1:读完并解析成功 0:还在进行/超时/校验失败
 */
u8 Motor_AsyncPoll(u8 *dat)
{
    u8 frame[4], i, crc, rx_crc, rlen;

    if (!g_async_act)
        return 0;

    /* 阶段0：等上一写应答排空 + 线路安静后发读帧。
     * 排空从【最后一次写帧发完】起算(>=MOTOR_ASYNC_DRAIN_MS)：点动连发4次写，应答8字节约8.3ms+处理延时，
     * 若只按发起时刻等5ms，应答没到齐就被清，残留字节混进应答->CRC失败整帧丢弃->下一轮重试(角度刷新偶发卡顿)。
     * 线路安静判定：残留/迟到字节还在收(40ms内RX_Cnt还在涨)就继续等，防迟到应答混进下一轮被当新数据。 */
    if (g_async_phase == 0)
    {
        u16 now = SysTick_GetTick();
        if ((u16)(now - g_async_tick) < 5)                         /* 基本节奏 */
            return 0;
        if ((u16)(now - g_last_write_tick) < MOTOR_ASYNC_DRAIN_MS) /* 写应答排空 */
            return 0;
        if (COM2.RX_Cnt != g_async_rx_cnt)                         /* 还有字节在进：刷新安静基准 */
        {
            g_async_rx_cnt  = COM2.RX_Cnt;
            g_async_rx_tick = now;
        }
        if (COM2.RX_Cnt > 0 && (u16)(now - g_async_rx_tick) < MOTOR_ASYNC_IDLE_MS)
            return 0;                                              /* 线路未安静：继续排空 */
        g_async_phase = 1;
        g_async_rx_cnt  = 0;
        g_async_rx_tick = now;                                     /* 阶段1空闲基准：等首字节 */

        COM2.RX_Cnt = 0;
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

    /* 阶段1：等应答收完（UART2 中断填缓冲，这里不阻塞）。
     * 字节间空闲超时：收到首字节后 40ms 无新字节=半截/垃圾帧，快速放弃重试；
     * 首字节都等不到才走 1s 总超时（VFD 忙时应答可能晚到，不轻易丢）。 */
    if (COM2.RX_Cnt < (u16)(g_async_len + 2))
    {
        u16 now = SysTick_GetTick();
        if (COM2.RX_Cnt != g_async_rx_cnt)                         /* 有新字节：刷新空闲基准 */
        {
            g_async_rx_cnt  = COM2.RX_Cnt;
            g_async_rx_tick = now;
        }
        if (COM2.RX_Cnt > 0 && (u16)(now - g_async_rx_tick) >= MOTOR_ASYNC_IDLE_MS)
        {
            g_async_act = 0;               /* 半截/垃圾帧：字节间断流超时，快速放弃 */
            COM2.RX_Cnt = 0;
            g_async_rx_cnt = 0;
        }
        else if ((u16)(now - g_async_tick) > MOTOR_ASYNC_RESP_TIMEOUT)
        {
            g_async_act = 0;               /* 整读无应答超时，下个周期重试 */
            COM2.RX_Cnt = 0;
            g_async_rx_cnt = 0;
        }
        return 0;
    }

    rlen   = RX2_Buffer[0];
    rx_crc = Motor_CRC8(RX2_Buffer, (u8)(rlen + 1));
    if (rlen != g_async_len || rx_crc != RX2_Buffer[rlen + 1])
    {
        g_async_act = 0;                   /* 长度/CRC 错，丢弃 */
        g_async_rx_cnt = 0;
        COM2.RX_Cnt = 0;
        return 0;
    }
    for (i = 0; i < rlen; i++)
        dat[i] = RX2_Buffer[1 + i];

    g_async_act = 0;
    COM2.RX_Cnt = 0;
    return 1;
}

/**
 * @brief 启动异步读 0x20 位置块（22 字节）
 */
u8 Motor_AsyncReadPosSpeed(void)
{
    return Motor_AsyncRead(REG_CUR_POSITION, 22);
}
/**
 * @brief 查询异步读是否进行中（供上层决定是否重新发起）
 * @return 1=进行中 0=空闲/已被写命令取消
 */
u8 Motor_AsyncBusy(void)
{
    return g_async_act;
}


/**
 * @brief 轮询异步读结果并解析位置+速度
 * @param pos 输出位置（度）
 * @param spd 输出速度 (Hz)
 * @return 1:成功 0:还在进行/失败
 */
u8 Motor_AsyncPollPosSpeed(float *pos, float *spd)
{
    u8 buf[22];

    if (!Motor_AsyncPoll(buf))
        return 0;
    if (pos)
        *pos = Motor_LittleToFloat(buf + VFD_BLOCK_POS_OFF);
    if (spd)
        *spd = Motor_LittleToFloat(buf + VFD_BLOCK_SPEED_OFF);
    g_last_pos        = Motor_LittleToFloat(buf + VFD_BLOCK_POS_OFF);
    g_last_pos_valid  = 1;
    return 1;
}

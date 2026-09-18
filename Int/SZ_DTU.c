/**
 * @file    SZ_DTU.c
 * @brief   顺舟透传 DTU 通信实现
 *
 * UART4：P0.2=RX4，P0.3=TX4，115200 8N1
 * Timer4：只给 UART4 做波特率源，禁止再做其他计时。
 * 超时和心跳统一使用 SysTick_GetTick()。
 *
 * 文件内 static 变量统一使用 s_ 前缀。
 */
#include "SZ_DTU.h"
#include "Queue.h"
#include "Config.h"
#include "STC8G_H_UART.h"
#include "STC8G_H_NVIC.h"
#include "STC8G_H_Switch.h"
#include "SysTick.h"

/* 单条协议帧最大长度，包含 '$'、CRC、CRLF 和结束符 */
#define SZ_DTU_FRAME_MAX        80

/* UART4 接收字节队列大小 */
#define SZ_DTU_RX_BUF_SIZE      96

/* 保存最近一次 ACK 内容的最大长度 */
#define SZ_DTU_ACK_MAX          12

/* MCU 应用心跳周期 */
#define SZ_DTU_HEARTBEAT_MS     5000

/* 帧类型 */
#define SZ_DTU_TYPE_CMD         'C'
#define SZ_DTU_TYPE_ACK         'A'
#define SZ_DTU_TYPE_STATUS      'S'
#define SZ_DTU_TYPE_HEARTBEAT   'H'

/* UART4 接收队列，复用 Com/Queue.c */
static Queue_t s_rx_q;
static u8 xdata s_rx_buf[SZ_DTU_RX_BUF_SIZE];

/* 行缓冲和发送缓冲，各一份 */
static char xdata s_line_buf[SZ_DTU_FRAME_MAX];
static char xdata s_tx_buf[SZ_DTU_FRAME_MAX];

/* 当前接收行的长度，以及本行是否已经超长 */
static u8 s_line_len;
static u8 s_line_overflow;

/* 当前最多只保存一条待处理命令 */
static SZ_DTU_Event_t xdata s_pending_event;
static u8 s_pending_valid;

/* 命令去重 */
static u16  s_last_cmd_seq;
static u8   s_last_cmd_seen;
static u8   s_last_ack_valid;
static char s_last_ack[SZ_DTU_ACK_MAX];

/* 发送序号 */
static u16 s_next_seq;

/* 心跳 */
static u16 s_hb_tick;

/* UART4 是否初始化成功 */
static u8 s_uart_ready;

static void SZ_DTU_RxPush(u8 dat);
static void SZ_DTU_FeedByte(u8 ch);
static u8 SZ_DTU_ParseLine(char *line, SZ_DTU_Event_t *evt);
static u8 SZ_DTU_BuildFrame(u8 type, u16 seq, const char *cmd,
                            const char *arg, char *out, u8 *out_len);
static void SZ_DTU_WriteFrame(const char *buf, u8 len);
static u8 SZ_DTU_SendFrame(u8 type, u16 seq, const char *cmd, const char *arg);
static u16 SZ_DTU_NextSeq(void);
static u8 SZ_DTU_SendHeartbeat(void);

/**
 * @brief UART4 中断接收一个字节，压入公共字节队列
 *
 * @note 中断里面只入队，不解析协议。
 * @note 队列满时直接丢弃本字节，避免在中断中等待或阻塞。
 */
static void SZ_DTU_RxPush(u8 dat)
{
    (void)EnQueue(&s_rx_q, dat);
}

/**
 * @brief UART4 中断服务函数
 *
 * @note RI4 表示收到一个字节，TI4 表示发送完成。
 * @note 当前 UART4 发送为阻塞方式，发送完成后必须清除 TX_busy，
 *       否则下一次 TX4_write2buff() 会一直等待。
 */
void UART4_ISR_Handler(void) interrupt UART4_VECTOR
{
    if (S4CON & 0x01)
    {
        SZ_DTU_RxPush(S4BUF);
        S4CON &= ~0x01;
    }

    if (S4CON & 0x02)
    {
        S4CON &= ~0x02;
        COM4.B_TX_busy = 0;
    }
}

/**
 * @brief CRC8，多项式 0x07，初值 0x00
 *
 * @param buf 参与计算的数据首地址
 * @param len 参与计算的字节数
 *
 * @note 发送时 CRC 从帧类型字符开始计算，到参数字段结束。
 */
static u8 SZ_DTU_Crc8(const u8 *buf, u8 len)
{
    u8 crc;
    u8 i;

    crc = 0;

    while (len--)
    {
        crc ^= *buf++;

        for (i = 0; i < 8; i++)
        {
            if (crc & 0x80)
                crc = (u8)((crc << 1) ^ 0x07);
            else
                crc = (u8)(crc << 1);
        }
    }

    return crc;
}

/**
 * @brief 十六进制半字节转字符 CRC数值改为字符串发出
 *
 * @note 例如 0x0A 会转换成字符 'A'。
 */
static char SZ_DTU_HexDigit(u8 v)
{
    v &= 0x0F;

    if (v < 10)
        return (char)('0' + v);

    return (char)('A' + (v - 10));
}

/**
 * @brief 十六进制字符转数值，错误返回 0xFF 十六进制转实际数字 用于解析CRC是否正确
 *
 * @note 支持 '0' 到 '9'、'A' 到 'F' 和 'a' 到 'f'。
 */
static u8 SZ_DTU_HexValue(char c)
{
    if (c >= '0' && c <= '9')
        return (u8)(c - '0');

    if (c >= 'A' && c <= 'F')
        return (u8)(c - 'A' + 10);

    if (c >= 'a' && c <= 'f')
        return (u8)(c - 'a' + 10);

    return 0xFF;
}

/**
 * @brief 复制字符串，空串按 "0" 处理 为了把临时缓冲区的字符数据完整复制到结构体中
 *
 * @param dst     目标缓冲区
 * @param src     源字符串
 * @param max_len 目标缓冲区总长度，包含字符串结束符
 *
 * @return 1 表示复制成功，0 表示目标缓冲区空间不足
 *
 * @note 避免命令事件一直引用临时行缓冲区，行缓冲区下一次接收时会被覆盖。
 */
static u8 SZ_DTU_CopyText(char *dst, const char *src, u8 max_len)
{
    u8 n;

    n = 0;

    if (src == 0 || *src == 0)
        src = "0";

    while (*src != 0)
    {
        if ((u8)(n + 1) >= max_len)
            return 0;

        dst[n++] = *src++;
    }

    dst[n] = 0;
    return 1;
}

/**
 * @brief 复制命令事件
 *
 * @note 把解析出来的一条完整命令复制到目标结构体。
 *       这样业务层拿到的是独立的一份数据，不受后续串口接收影响。
 */
static void SZ_DTU_CopyEvent(SZ_DTU_Event_t *dst, const SZ_DTU_Event_t *src)
{
    dst->seq = src->seq;
    SZ_DTU_CopyText(dst->cmd, src->cmd, SZ_DTU_CMD_MAX);
    SZ_DTU_CopyText(dst->arg, src->arg, SZ_DTU_ARG_MAX);
}

/**
 * @brief 把一个文本字段追加到协议帧末尾
 *
 * @param out       正在组装的协议帧缓冲区
 * @param pos       当前写位置，函数会把写位置往后移动
 * @param text      要追加的字段内容
 *
 * @return 1 追加成功
 * @return 0 字段为空、字段含逗号/CR/LF，或者帧缓冲区空间不足
 *
 * @note 字段不允许包含 ',' '\r' '\n'，否则会破坏协议结构。
 * @note 空字段统一追加为 "0"。
 */
static u8 SZ_DTU_AppendText(char *out, u8 *pos, const char *text)
{
    if (text == 0 || *text == 0)
        text = "0";

    while (*text != 0)
    {
        if (*text == ',' || *text == '\r' || *text == '\n')
            return 0;

        if (*pos >= (SZ_DTU_FRAME_MAX - 8))
            return 0;

        out[(*pos)++] = *text++;
    }

    return 1;
}

/**
 * @brief 序号固定输出为 5 位十进制 把数字值转换为字符 因为ascii中字符数值是连续的 1 + '0'算出的ascii就是'1'的ascii值 也就对应了'1' 2 3等规律一样
 *
 * @note 例如序号 12 会输出成字符序列 "00012"。
 */
static void SZ_DTU_AppendSeq(char *out, u8 *pos, u16 seq)
{
    out[(*pos)++] = (char)('0' + ((seq / 10000) % 10));
    out[(*pos)++] = (char)('0' + ((seq / 1000) % 10));
    out[(*pos)++] = (char)('0' + ((seq / 100) % 10));
    out[(*pos)++] = (char)('0' + ((seq / 10) % 10));
    out[(*pos)++] = (char)('0' + (seq % 10));
}

/**
 * @brief 构造协议帧
 *
 * CRC 从类型字符开始，到参数字段结束。
 *
 * 输出格式：
 * $<类型>,<5位序号>,<命令>,<参数>,<CRC8>\r\n
 */
static u8 SZ_DTU_BuildFrame(u8 type, u16 seq, const char *cmd,
                            const char *arg, char *out, u8 *out_len)
{
    u8 idx;
    u8 crc;
    u8 hi;
    u8 lo;

    if (cmd == 0)
        return 0;

    if (type != SZ_DTU_TYPE_CMD &&
        type != SZ_DTU_TYPE_ACK &&
        type != SZ_DTU_TYPE_STATUS &&
        type != SZ_DTU_TYPE_HEARTBEAT)
    {
        return 0;
    }

    idx = 0;

    out[idx++] = '$';
    out[idx++] = (char)type;
    out[idx++] = ',';

    if (idx > (SZ_DTU_FRAME_MAX - 12))
        return 0;

    SZ_DTU_AppendSeq(out, &idx, seq);
    out[idx++] = ',';

    if (!SZ_DTU_AppendText(out, &idx, cmd))
        return 0;

    out[idx++] = ',';

    if (!SZ_DTU_AppendText(out, &idx, arg))
        return 0;

    if (idx > (SZ_DTU_FRAME_MAX - 6))
        return 0;

    crc = SZ_DTU_Crc8((const u8 *)&out[1], (u8)(idx - 1));

    out[idx++] = ',';
    hi = (u8)(crc >> 4);
    lo = (u8)(crc & 0x0F);
    out[idx++] = SZ_DTU_HexDigit(hi);
    out[idx++] = SZ_DTU_HexDigit(lo);
    out[idx++] = '\r';
    out[idx++] = '\n';
    out[idx] = 0;

    *out_len = idx;
    return 1;
}

/**
 * @brief 逐字节发送
 *
 * @note 当前 UART4 使用阻塞发送，因此这里直接循环写完整帧即可。
 */
static void SZ_DTU_WriteFrame(const char *buf, u8 len)
{
    u8 i;

    for (i = 0; i < len; i++)
        TX4_write2buff((u8)buf[i]);
}

/**
 * @brief 查找指定字符
 *
 * @param s     要查找的字符串
 * @param start 从该下标开始查找
 * @param ch    要查找的字符
 *
 * @return 找到时返回字符下标，未找到返回 0xFF
 */
static u8 SZ_DTU_FindChar(const char *s, u8 start, char ch)
{
    while (s[start] != 0)
    {
        if (s[start] == ch)
            return start;

        start++;
    }

    return 0xFF;
}

/**
 * @brief 解析 1 到 5 位十进制序号
 *
 * @return 1 表示解析成功，0 表示序号格式错误
 */
static u8 SZ_DTU_ParseSeq(const char *s, u16 *seq)
{
    u8 i;
    u16 v;

    i = 0;
    v = 0;

    while (s[i] != 0)
    {
        if (i >= 5)
            return 0;

        if (s[i] < '0' || s[i] > '9')
            return 0;

        v = (u16)(v * 10 + (u8)(s[i] - '0'));
        i++;
    }

    if (i == 0)
        return 0;

    *seq = v;
    return 1;
}

/**
 * @brief 解析一条完整的 $C 命令帧
 *
 * 输入格式：
 * $C,00001,OPEN,0,CRC
 *
 * @return 1 表示协议和 CRC 均正确，0 表示无效帧
 *
 * @note 本函数会在 line 中把逗号临时改成结束符，以便拆分字段。
 */
static u8 SZ_DTU_ParseLine(char *line, SZ_DTU_Event_t *evt)
{
    u8 c1;
    u8 c2;
    u8 c3;
    u8 c4;
    u8 hi;
    u8 lo;
    u8 crc_calc;
    u16 seq;

    if (line[0] != '$' ||
        line[1] != SZ_DTU_TYPE_CMD ||
        line[2] != ',')
    {
        return 0;
    }

    c1 = 2;

    c2 = SZ_DTU_FindChar(line, (u8)(c1 + 1), ',');
    if (c2 == 0xFF)
        return 0;

    c3 = SZ_DTU_FindChar(line, (u8)(c2 + 1), ',');
    if (c3 == 0xFF)
        return 0;

    c4 = SZ_DTU_FindChar(line, (u8)(c3 + 1), ',');
    if (c4 == 0xFF)
        return 0;

    if (line[c4 + 1] == 0 ||
        line[c4 + 2] == 0 ||
        line[c4 + 3] != 0)
    {
        return 0;
    }

    hi = SZ_DTU_HexValue(line[c4 + 1]);
    lo = SZ_DTU_HexValue(line[c4 + 2]);

    if (hi == 0xFF || lo == 0xFF)
        return 0;

    crc_calc = SZ_DTU_Crc8((const u8 *)&line[1], (u8)(c4 - 1));

    if (crc_calc != (u8)((hi << 4) | lo))
        return 0;

    line[c1] = 0;
    line[c2] = 0;
    line[c3] = 0;
    line[c4] = 0;

    if (!SZ_DTU_ParseSeq(&line[3], &seq))
        return 0;

    if (!SZ_DTU_CopyText(evt->cmd, &line[c2 + 1], SZ_DTU_CMD_MAX))
        return 0;

    if (!SZ_DTU_CopyText(evt->arg, &line[c3 + 1], SZ_DTU_ARG_MAX))
        return 0;

    evt->seq = seq;
    return 1;
}

/**
 * @brief 处理一条完整命令行
 *
 * @note 相同序号命令只执行一次。
 * @note 如果同序号命令已经回复过 ACK，则重复命令直接重发上次 ACK。
 * @note 如果业务层还没取走上一条命令，则新命令回复 BUSY。
 */
static void SZ_DTU_ProcessLine(char *line)
{
    SZ_DTU_Event_t evt;

    if (!SZ_DTU_ParseLine(line, &evt))
        return;

    /* 相同序号重复命令 */
    if (s_last_cmd_seen && evt.seq == s_last_cmd_seq)
    {
        if (s_last_ack_valid)
            (void)SZ_DTU_SendAck(s_last_cmd_seq, s_last_ack);

        return;
    }

    /* 上一条命令还没有被业务层取走 */
    if (s_pending_valid)
    {
        (void)SZ_DTU_SendAck(evt.seq, "BUSY");
        return;
    }

    s_last_cmd_seq = evt.seq;
    s_last_cmd_seen = 1;
    s_last_ack_valid = 0;

    SZ_DTU_CopyEvent(&s_pending_event, &evt);
    s_pending_valid = 1;
}

/**
 * @brief 串口字节组装成完整行
 *
 * @note '$' 表示新帧开始，收到后丢弃之前没有结束的半帧。
 * @note '\n' 表示一帧结束，并自动去掉前面的 '\r'。
 * @note 一行超长后标记 overflow，本行直接丢弃，直到下一个 '\n' 恢复。
 */
static void SZ_DTU_FeedByte(u8 ch)
{
    if (ch == '$')
    {
        s_line_len = 0;
        s_line_overflow = 0;
        s_line_buf[s_line_len++] = '$';
        return;
    }

    if (s_line_len == 0)
        return;

    if (ch == '\n')
    {
        if (!s_line_overflow)
        {
            if (s_line_len > 0 && s_line_buf[s_line_len - 1] == '\r')
                s_line_len--;

            s_line_buf[s_line_len] = 0;

            if (s_line_len > 0)
                SZ_DTU_ProcessLine(s_line_buf);
        }

        s_line_len = 0;
        s_line_overflow = 0;
        return;
    }

    if (s_line_overflow)
        return;

    if (s_line_len >= (SZ_DTU_FRAME_MAX - 1))
    {
        s_line_overflow = 1;
        return;
    }

    s_line_buf[s_line_len++] = (char)ch;
}

/**
 * @brief 初始化 UART4
 * @note  必须在 EA=1 之前调用
 */
void SZ_DTU_Init(void)
{
    COMx_InitDefine com;

    s_uart_ready = 0;

    Queue_Init(&s_rx_q, s_rx_buf, sizeof(s_rx_buf));

    s_line_len = 0;
    s_line_overflow = 0;

    s_pending_valid = 0;

    s_last_cmd_seq = 0;
    s_last_cmd_seen = 0;
    s_last_ack_valid = 0;
    s_last_ack[0] = 0;

    s_next_seq = 1;
    s_hb_tick = 0;

    /* P0.2 = RX4，高阻输入 */
    P0M1 |= 0x04;
    P0M0 &= ~0x04;

    /* P0.3 = TX4，推挽输出 */
    P0M1 &= ~0x08;
    P0M0 |= 0x08;

    /* 明确使用 UART4 默认引脚 P0.2/P0.3 */
    UART4_SW(UART4_SW_P02_P03);

    CLR_RI4();
    CLR_TI4();
    COM4.B_TX_busy = 0;

    com.UART_Mode       = UART_8bit_BRTx;
    com.UART_BRT_Use    = BRT_Timer4;
    com.UART_BaudRate   = 115200UL;
    com.Morecommunicate = DISABLE;
    com.UART_RxEnable   = ENABLE;
    com.BaudRateDouble  = DISABLE;

    if (UART_Configuration(UART4, &com) != SUCCESS)
        return;

    NVIC_UART4_Init(ENABLE, Priority_2);

    s_hb_tick = SysTick_GetTick();
    s_uart_ready = 1;
}

/**
 * @brief DTU 周期任务
 *
 * @note 放在主循环中反复调用。
 * @note 每次把接收队列里的字节全部处理完，然后检查应用层心跳时间。
 */
void SZ_DTU_Task(void)
{
    u8  ch;
    u16 now;

    if (!s_uart_ready)
        return;

    while (Dequeue(&s_rx_q, &ch))
        SZ_DTU_FeedByte(ch);

    now = SysTick_GetTick();

    if ((u16)(now - s_hb_tick) >= SZ_DTU_HEARTBEAT_MS)
    {
        s_hb_tick = now;
        (void)SZ_DTU_SendHeartbeat();
    }
}

/**
 * @brief 取一条云端命令
 *
 * @return SZ_DTU_OK 表示成功取到命令，SZ_DTU_FAIL 表示当前没有命令
 *
 * @note 取走后 s_pending_valid 清零，业务层可以处理下一条命令。
 */
u8 SZ_DTU_GetEvent(SZ_DTU_Event_t *evt)
{
    if (evt == 0 || !s_pending_valid)
        return SZ_DTU_FAIL;

    SZ_DTU_CopyEvent(evt, &s_pending_event);
    s_pending_valid = 0;

    return SZ_DTU_OK;
}

/**
 * @brief 发送普通帧
 *
 * @note ACK、状态、心跳最终都通过本函数组帧并发送。
 */
static u8 SZ_DTU_SendFrame(u8 type, u16 seq, const char *cmd, const char *arg)
{
    u8 len;

    if (!s_uart_ready)
        return SZ_DTU_FAIL;

    if (!SZ_DTU_BuildFrame(type, seq, cmd, arg, s_tx_buf, &len))
        return SZ_DTU_FAIL;

    SZ_DTU_WriteFrame(s_tx_buf, len);
    return SZ_DTU_OK;
}

/**
 * @brief 发送命令 ACK
 *
 * @param seq    对应命令的序号
 * @param result ACK 结果，例如 "OK"、"BUSY"、"REJECT"
 *
 * @note 如果本 ACK 对应最近一次命令，则缓存结果。
 *       云端重复发送同序号命令时，可以重发同一条 ACK。
 */
u8 SZ_DTU_SendAck(u16 seq, const char *result)
{
    u8 ok;

    ok = SZ_DTU_SendFrame(SZ_DTU_TYPE_ACK, seq, result, "0");

    if (seq == s_last_cmd_seq)
    {
        SZ_DTU_CopyText(s_last_ack, result, SZ_DTU_ACK_MAX);
        s_last_ack_valid = ok;
    }

    return ok;
}

/**
 * @brief 发送状态帧
 *
 * @param status 状态名称，例如 "DOOR=OPEN"
 * @param arg    附加参数，例如 "POS=100"
 *
 * @note 状态帧使用新的发送序号。
 */
u8 SZ_DTU_SendStatus(const char *status, const char *arg)
{
    return SZ_DTU_SendFrame(SZ_DTU_TYPE_STATUS,
                            SZ_DTU_NextSeq(),
                            status,
                            arg);
}

/**
 * @brief 发送 MCU 应用心跳
 *
 * 格式：
 * $H,00003,PING,0,CRC
 */
static u8 SZ_DTU_SendHeartbeat(void)
{
    return SZ_DTU_SendFrame(SZ_DTU_TYPE_HEARTBEAT,
                            SZ_DTU_NextSeq(),
                            "PING",
                            "0");
}

/**
 * @brief 获取下一个发送序号
 *
 * @note 序号范围为 1 到 99999，超过 99999 后从 1 重新开始。
 */
static u16 SZ_DTU_NextSeq(void)
{
    u16 seq;

    seq = s_next_seq;

    s_next_seq++;
    if (s_next_seq > 99999)
        s_next_seq = 1;

    return seq;
}
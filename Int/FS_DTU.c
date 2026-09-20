/**
 * @file    FS_DTU.c
 * @brief   飞思创 MQTT 透传接口实现
 *
 * 硬件：
 *   UART4，P0.2=RX4，P0.3=TX4，115200 8N1。
 *
 * MQTT 主题：
 *   订阅：door/${IMEI}/cmd
 *   发布：door/${IMEI}/state
 *
 * ASCII 帧格式：
 *   云端下发：$C,<序号>,<命令>,<参数>,<CRC8>\r\n
 *   设备 ACK：$A,<序号>,<结果>,<参数>,<CRC8>\r\n
 *   设备状态：$S,<序号>,<状态>,<参数>,<CRC8>\r\n
 *   设备心跳：$H,<序号>,PING,0,<CRC8>\r\n
 *
 * CRC8：
 *   多项式 0x07，初值 0x00。
 *   从类型字符开始计算，到参数字段结束。
 *
 * 示例：
 *   $C,00001,OPEN,0,73\r\n
 *   $A,00001,OK,0,98\r\n
 *   $S,00002,DOOR=OPEN,POS=100,67\r\n
 *   $H,00003,PING,0,B7\r\n
 */
#include "FS_DTU.h"
#include "Config.h"
#include "STC8G_H_UART.h"
#include "STC8G_H_NVIC.h"
#include "STC8G_H_Switch.h"
#include "SysTick.h"
#include "STC8H.h"

/* 一行协议的最大长度，包含 '$'，不包含结束符 */
#define FS_DTU_FRAME_MAX            80

/* UART4 接收环形缓冲区大小，必须是 2 的幂 */
#define FS_DTU_RX_BUF_SIZE          128
#define FS_DTU_RX_BUF_MASK          (FS_DTU_RX_BUF_SIZE - 1)

/* ACK 结果字符串最大长度 */
#define FS_DTU_ACK_MAX              12

/* 心跳发送周期 */
#define FS_DTU_HEARTBEAT_MS         5000

/* 帧类型 */
#define FS_DTU_TYPE_COMMAND         'C'
#define FS_DTU_TYPE_ACK             'A'
#define FS_DTU_TYPE_STATUS          'S'
#define FS_DTU_TYPE_HEARTBEAT       'H'

/* DTU 原始字节接收环形缓冲区 */
static volatile u8 xdata s_rx_buf[FS_DTU_RX_BUF_SIZE];
static volatile u8 s_rx_read;
static volatile u8 s_rx_write;

/* 当前正在组装的一行 */
static char xdata s_line_buf[FS_DTU_FRAME_MAX];
static u8 s_line_len;
static u8 s_line_overflow;

/* 发送组帧缓冲区 */
static char xdata s_tx_buf[FS_DTU_FRAME_MAX];

/* 当前最多保存一条等待业务层处理的命令 */
static FS_DTU_Command_t xdata s_pending_cmd;
static u8 s_pending_valid;

/* 命令去重 */
static u16  s_last_cmd_seq;
static u8   s_last_cmd_seen;
static u8   s_last_ack_valid;
static char s_last_ack[FS_DTU_ACK_MAX];

/* 发送序号 */
static u16 s_next_seq;

/* 心跳计时 */
static u16 s_hb_tick;

/* UART4 初始化结果 */
static u8 s_uart_ready;

/* MQTT 连接状态，由后续配置层设置 */
static u8 s_mqtt_ready;

/**
 * @brief  从 UART4 中断提交一个原始 ASCII 字节
 *
 * @param  dat UART4 收到的原始字节
 *
 * @note   本函数只能由 User/ISR.c 中的 UART4 中断服务函数调用。
 * @note   本函数不调用公共 EnQueue()，避免非重入问题。
 * @note   队列满时直接丢弃当前字节，不等待、不阻塞中断。
 */
void FS_DTU_RxIsrByte(u8 dat)
{
    u8 next;

    next = (u8)((s_rx_write + 1) & FS_DTU_RX_BUF_MASK);

    if (next == s_rx_read)
        return;

    s_rx_buf[s_rx_write] = dat;
    s_rx_write = next;
}

/**
 * @brief  计算 CRC8
 *
 * @param  buf 待计算数据的起始地址
 * @param  len 待计算字节数
 *
 * @return CRC8 结果
 *
 * @note   多项式为 0x07，初值为 0x00。
 * @note   组帧时从类型字符开始计算，不计算开头的 '$'，
 *         也不计算 CRC 字段本身。
 */
static u8 FS_DTU_Crc8(const u8 *buf, u8 len)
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
 * @brief  把一个半字节转换成大写十六进制字符
 *
 * @param  v 待转换的值，只使用低 4 位
 *
 * @return '0'~'9' 或 'A'~'F'
 */
static char FS_DTU_HexDigit(u8 v)
{
    v &= 0x0F;

    if (v < 10)
        return (char)('0' + v);

    return (char)('A' + (v - 10));
}

/**
 * @brief  把十六进制字符转换成数值
 *
 * @param  c 待转换字符
 *
 * @return 0~15 表示转换成功，0xFF 表示字符非法
 */
static u8 FS_DTU_HexValue(char c)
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
 * @brief  把字符串复制到固定长度缓冲区
 *
 * @param  dst     目标缓冲区
 * @param  src     源字符串
 * @param  max_len 目标缓冲区总长度，包含结束符
 *
 * @return 1 表示复制成功，0 表示目标缓冲区不够或参数非法
 *
 * @note   源字符串为空或为空指针时，按字符串 "0" 处理。
 */
static u8 FS_DTU_CopyText(char *dst, const char *src, u8 max_len)
{
    u8 n;

    if (dst == 0 || max_len == 0)
        return 0;

    if (src == 0 || *src == 0)
        src = "0";

    n = 0;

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
 * @brief  在字符串中查找指定字符
 *
 * @param  s     被查找字符串
 * @param  start 起始下标
 * @param  ch    要查找的字符
 *
 * @return 找到时返回下标，未找到返回 0xFF
 *
 * @note   遇到字符串结束符时停止查找。
 */
static u8 FS_DTU_FindChar(const char *s, u8 start, char ch)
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
 * @brief  解析十进制序号
 *
 * @param  s   以 '\0' 结束的序号字符串
 * @param  seq 用于保存解析结果
 *
 * @return 1 表示成功，0 表示格式错误或序号为 0
 *
 * @note   云端序号允许 1~5 位十进制。
 */
static u8 FS_DTU_ParseSeq(const char *s, u16 *seq)
{
    u8 i;
    u16 v;

    if (s == 0 || seq == 0)
        return 0;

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

    if (i == 0 || v == 0)
        return 0;

    *seq = v;
    return 1;
}

/**
 * @brief  向组帧缓冲区追加一个文本字段
 *
 * @param  out  组帧缓冲区
 * @param  pos  当前写入位置
 * @param  text 待追加文本
 *
 * @return 1 表示成功，0 表示参数非法或缓冲区不足
 *
 * @note   空字符串按 "0" 处理。
 * @note   字段中禁止出现逗号、CR、LF。
 */
static u8 FS_DTU_AppendText(char *out, u8 *pos, const char *text)
{
    if (out == 0 || pos == 0)
        return 0;

    if (text == 0 || *text == 0)
        text = "0";

    while (*text != 0)
    {
        if (*text == ',' || *text == '\r' || *text == '\n')
            return 0;

        if (*pos >= (FS_DTU_FRAME_MAX - 8))
            return 0;

        out[(*pos)++] = *text++;
    }

    return 1;
}

/**
 * @brief  向组帧缓冲区追加固定 5 位十进制序号
 *
 * @param  out 组帧缓冲区
 * @param  pos 当前写入位置
 * @param  seq 序号，范围 1~99999
 *
 * @note   例如序号 1 输出为 "00001"。
 * @note   本函数不检查 seq 范围，调用前必须确认序号有效。
 */
static void FS_DTU_AppendSeq(char *out, u8 *pos, u16 seq)
{
    out[(*pos)++] = (char)('0' + ((seq / 10000) % 10));
    out[(*pos)++] = (char)('0' + ((seq / 1000) % 10));
    out[(*pos)++] = (char)('0' + ((seq / 100) % 10));
    out[(*pos)++] = (char)('0' + ((seq / 10) % 10));
    out[(*pos)++] = (char)('0' + (seq % 10));
}

/**
 * @brief  构造一帧 ASCII 协议数据
 *
 * @param  type    帧类型：C、A、S、H
 * @param  seq     序号，范围 1~99999
 * @param  cmd     命令、结果或状态名称
 * @param  arg     附加参数，空指针或空字符串按 "0" 处理
 * @param  out     输出缓冲区
 * @param  out_len 用于返回输出长度，不包含结束符
 *
 * @return 1 表示组帧成功，0 表示参数或缓冲区不合法
 *
 * @note   输出格式为 $<类型>,<序号>,<命令>,<参数>,<CRC>\r\n。
 */
static u8 FS_DTU_BuildFrame(u8 type, u16 seq, const char *cmd,
                            const char *arg, char *out, u8 *out_len)
{
    u8 idx;
    u8 crc;
    u8 hi;
    u8 lo;

    if (out == 0 || out_len == 0 || cmd == 0 || *cmd == 0)
        return 0;

    if (seq == 0 || seq > 99999)
        return 0;

    if (type != FS_DTU_TYPE_COMMAND &&
        type != FS_DTU_TYPE_ACK &&
        type != FS_DTU_TYPE_STATUS &&
        type != FS_DTU_TYPE_HEARTBEAT)
    {
        return 0;
    }

    idx = 0;

    out[idx++] = '$';
    out[idx++] = (char)type;
    out[idx++] = ',';

    FS_DTU_AppendSeq(out, &idx, seq);
    out[idx++] = ',';

    if (!FS_DTU_AppendText(out, &idx, cmd))
        return 0;

    out[idx++] = ',';

    if (!FS_DTU_AppendText(out, &idx, arg))
        return 0;

    if (idx > (FS_DTU_FRAME_MAX - 6))
        return 0;

    crc = FS_DTU_Crc8((const u8 *)&out[1], (u8)(idx - 1));

    out[idx++] = ',';
    hi = (u8)(crc >> 4);
    lo = (u8)(crc & 0x0F);
    out[idx++] = FS_DTU_HexDigit(hi);
    out[idx++] = FS_DTU_HexDigit(lo);
    out[idx++] = '\r';
    out[idx++] = '\n';
    out[idx] = 0;

    *out_len = idx;
    return 1;
}

/**
 * @brief  通过 UART4 逐字节写出一帧数据
 *
 * @param  buf 待发送数据
 * @param  len 数据长度
 *
 * @note   当前 UART4 为阻塞发送方式，本函数会依次写完全部字节。
 */
static void FS_DTU_WriteFrame(const char *buf, u8 len)
{
    u8 i;

    for (i = 0; i < len; i++)
        TX4_write2buff((u8)buf[i]);
}

/**
 * @brief  把一个命令复制到另一个命令结构
 *
 * @param  dst 目标命令
 * @param  src 源命令
 *
 * @note   本函数用于把解析后的临时命令保存到待处理命令中。
 */
static void FS_DTU_CopyCommand(FS_DTU_Command_t *dst,
                               const FS_DTU_Command_t *src)
{
    dst->seq = src->seq;
    (void)FS_DTU_CopyText(dst->cmd, src->cmd, FS_DTU_CMD_MAX);
    (void)FS_DTU_CopyText(dst->arg, src->arg, FS_DTU_ARG_MAX);
}

/**
 * @brief  解析一条 $C 命令帧
 *
 * @param  line 完整的一行，不包含 CR、LF
 * @param  cmd  用于保存解析结果
 *
 * @return 1 表示帧格式和 CRC 均正确，0 表示无效帧
 *
 * @note   输入格式为 $C,<序号>,<命令>,<参数>,<CRC8>。
 * @note   本函数会临时把逗号替换为 '\0'，因此只能修改可变缓冲区。
 */
static u8 FS_DTU_ParseCommand(char *line, FS_DTU_Command_t *cmd)
{
    u8 c1;
    u8 c2;
    u8 c3;
    u8 hi;
    u8 lo;
    u8 crc_calc;
    u16 seq;

    if (line == 0 || cmd == 0)
        return 0;

    if (line[0] != '$' ||
        line[1] != FS_DTU_TYPE_COMMAND ||
        line[2] != ',')
    {
        return 0;
    }

    c1 = FS_DTU_FindChar(line, 3, ',');
    if (c1 == 0xFF)
        return 0;

    c2 = FS_DTU_FindChar(line, (u8)(c1 + 1), ',');
    if (c2 == 0xFF)
        return 0;

    c3 = FS_DTU_FindChar(line, (u8)(c2 + 1), ',');
    if (c3 == 0xFF)
        return 0;

    if (line[c3 + 1] == 0 ||
        line[c3 + 2] == 0 ||
        line[c3 + 3] != 0)
    {
        return 0;
    }

    hi = FS_DTU_HexValue(line[c3 + 1]);
    lo = FS_DTU_HexValue(line[c3 + 2]);

    if (hi == 0xFF || lo == 0xFF)
        return 0;

    crc_calc = FS_DTU_Crc8((const u8 *)&line[1], (u8)(c3 - 1));

    if (crc_calc != (u8)((hi << 4) | lo))
        return 0;

    if (!FS_DTU_ParseSeq(&line[3], &seq))
        return 0;

    if (line[c1 + 1] == 0)
        return 0;

    line[c1] = 0;
    line[c2] = 0;
    line[c3] = 0;

    cmd->seq = seq;

    if (!FS_DTU_CopyText(cmd->cmd, &line[c1 + 1], FS_DTU_CMD_MAX))
        return 0;

    if (!FS_DTU_CopyText(cmd->arg, &line[c2 + 1], FS_DTU_ARG_MAX))
        return 0;

    return 1;
}

/**
 * @brief  处理一条完整命令行
 *
 * @param  line 完整的一行，不包含 CR、LF
 *
 * @note   相同序号的命令只交给业务层一次。
 * @note   相同命令如果已经回复 ACK，会直接重发上次 ACK。
 * @note   上一条命令还没有被业务层取走时，新命令回复 BUSY。
 */
static void FS_DTU_ProcessLine(char *line)
{
    FS_DTU_Command_t cmd;

    if (!FS_DTU_ParseCommand(line, &cmd))
        return;

    if (s_last_cmd_seen && cmd.seq == s_last_cmd_seq)
    {
        if (s_last_ack_valid)
            (void)FS_DTU_SendAck(s_last_cmd_seq, s_last_ack);

        return;
    }

    if (s_pending_valid)
    {
        (void)FS_DTU_SendAck(cmd.seq, "BUSY");
        return;
    }

    s_last_cmd_seq = cmd.seq;
    s_last_cmd_seen = 1;
    s_last_ack_valid = 0;
    s_last_ack[0] = 0;

    FS_DTU_CopyCommand(&s_pending_cmd, &cmd);
    s_pending_valid = 1;
}

/**
 * @brief  把接收字节组装成完整行
 *
 * @param  ch UART4 收到的数据字节
 *
 * @note   '$' 表示新帧开始，收到后会丢弃之前未结束的半帧。
 * @note   '\n' 表示一帧结束，并自动去掉前面的 '\r'。
 * @note   一行超长后直接丢弃，直到下一个 '\n' 后恢复。
 */
static void FS_DTU_FeedByte(u8 ch)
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
                FS_DTU_ProcessLine(s_line_buf);
        }

        s_line_len = 0;
        s_line_overflow = 0;
        return;
    }

    if (s_line_overflow)
        return;

    if (s_line_len >= (FS_DTU_FRAME_MAX - 1))
    {
        s_line_overflow = 1;
        return;
    }

    s_line_buf[s_line_len++] = (char)ch;
}

/**
 * @brief  从 DTU 原始字节队列取一个字节
 *
 * @param  dat 用于保存取出的字节
 *
 * @return 1 表示取出成功，0 表示队列为空
 *
 * @note   本函数只由主循环中的 FS_DTU_Task() 调用。
 * @note   队列只有一个 UART4 中断生产者和一个主循环消费者。
 */
static u8 FS_DTU_RxQueuePop(u8 *dat)
{
    if (dat == 0 || s_rx_read == s_rx_write)
        return 0;

    *dat = s_rx_buf[s_rx_read];
    s_rx_read = (u8)((s_rx_read + 1) & FS_DTU_RX_BUF_MASK);

    return 1;
}

/**
 * @brief  获取下一个发送序号
 *
 * @return 1~99999 范围内的下一个序号
 *
 * @note   到达 99999 后回到 1 重新开始。
 */
static u16 FS_DTU_NextSeq(void)
{
    u16 seq;

    seq = s_next_seq;

    s_next_seq++;

    if (s_next_seq > 99999)
        s_next_seq = 1;

    return seq;
}

/**
 * @brief  构造并通过 UART4 发送一帧
 *
 * @param  type 帧类型
 * @param  seq  序号
 * @param  cmd  命令、结果或状态名称
 * @param  arg  附加参数
 *
 * @return FS_DTU_OK 表示发送成功，FS_DTU_FAIL 表示失败
 */
static u8 FS_DTU_SendFrame(u8 type, u16 seq,
                           const char *cmd, const char *arg)
{
    u8 len;

    if (!s_uart_ready)
        return FS_DTU_FAIL;

    if (!FS_DTU_BuildFrame(type, seq, cmd, arg, s_tx_buf, &len))
        return FS_DTU_FAIL;

    FS_DTU_WriteFrame(s_tx_buf, len);
    return FS_DTU_OK;
}

/**
 * @brief  构造并发送内部心跳帧
 *
 * @return FS_DTU_OK 表示发送成功，FS_DTU_FAIL 表示失败
 */
static u8 FS_DTU_SendHeartbeatInternal(void)
{
    return FS_DTU_SendFrame(FS_DTU_TYPE_HEARTBEAT,
                            FS_DTU_NextSeq(),
                            "PING",
                            "0");
}

/**
 * @brief  初始化 FS_DTU 通信接口
 *
 * @note   UART4 使用 P0.2=RX4、P0.3=TX4、115200 8N1。
 * @note   必须在全局中断 EA=1 之前调用。
 */
void FS_DTU_Init(void)
{
    COMx_InitDefine com;

    s_uart_ready = 0;
    s_mqtt_ready = 0;

    s_rx_read = 0;
    s_rx_write = 0;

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

    /* 使用 UART4 默认引脚 P0.2/P0.3 */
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
 * @brief  FS_DTU 周期任务
 *
 * @note   必须在主循环中持续调用。
 * @note   本函数不会把命令映射为应用事件。
 */
void FS_DTU_Task(void)
{
    u8  ch;
    u16 now;

    if (!s_uart_ready)
        return;

    while (FS_DTU_RxQueuePop(&ch))
        FS_DTU_FeedByte(ch);

    now = SysTick_GetTick();

    if (!s_mqtt_ready)
    {
        s_hb_tick = now;
        return;
    }

    if ((u16)(now - s_hb_tick) >= FS_DTU_HEARTBEAT_MS)
    {
        s_hb_tick = now;
        (void)FS_DTU_SendHeartbeatInternal();
    }
}

/**
 * @brief  获取一条已解析的云端命令
 *
 * @param  cmd 用于保存命令，不能为空
 *
 * @return FS_DTU_OK 表示取得命令，FS_DTU_FAIL 表示当前没有命令
 *
 * @note   取得命令后，内部待处理命令会被清除。
 */
u8 FS_DTU_GetCommand(FS_DTU_Command_t *cmd)
{
    if (cmd == 0 || !s_pending_valid)
        return FS_DTU_FAIL;

    FS_DTU_CopyCommand(cmd, &s_pending_cmd);
    s_pending_valid = 0;

    return FS_DTU_OK;
}

/**
 * @brief  回复云端命令 ACK
 *
 * @param  seq    对应命令的序号
 * @param  result 处理结果，例如 "OK"、"BUSY"、"REJECT"
 *
 * @return FS_DTU_OK 表示发送成功，FS_DTU_FAIL 表示失败
 *
 * @note   如果是最近一条命令，会缓存本次 ACK。
 * @note   相同序号命令再次到达时，会重发缓存的 ACK。
 */
u8 FS_DTU_SendAck(u16 seq, const char *result)
{
    u8 ok;

    ok = FS_DTU_SendFrame(FS_DTU_TYPE_ACK, seq, result, "0");

    if (seq == s_last_cmd_seq)
    {
        s_last_ack_valid = 0;

        if (ok && FS_DTU_CopyText(s_last_ack, result, FS_DTU_ACK_MAX))
            s_last_ack_valid = 1;
    }

    return ok;
}

/**
 * @brief  向云端上报状态
 *
 * @param  status 状态名称，例如 "DOOR=OPEN"
 * @param  arg    附加参数，例如 "POS=100"
 *
 * @return FS_DTU_OK 表示发送成功，FS_DTU_FAIL 表示失败
 *
 * @note   状态帧使用一个新的发送序号。
 */
u8 FS_DTU_SendStatus(const char *status, const char *arg)
{
    return FS_DTU_SendFrame(FS_DTU_TYPE_STATUS,
                            FS_DTU_NextSeq(),
                            status,
                            arg);
}

/**
 * @brief  发送心跳
 *
 * @return FS_DTU_OK 表示发送成功，FS_DTU_FAIL 表示失败
 *
 * @note   只有 MQTT 已连接时才会发送。
 */
u8 FS_DTU_SendHeartbeat(void)
{
    if (!s_mqtt_ready)
        return FS_DTU_FAIL;

    return FS_DTU_SendHeartbeatInternal();
}

/**
 * @brief  原样发送一段文本
 *
 * @param  text 以 '\0' 结束的文本
 *
 * @return FS_DTU_OK 表示发送成功，FS_DTU_FAIL 表示失败
 *
 * @note   不添加 '$'、CRC、CR、LF。
 * @note   仅用于调试或特殊用途。
 */
u8 FS_DTU_SendRaw(const char *text)
{
    if (!s_uart_ready || text == 0)
        return FS_DTU_FAIL;

    while (*text != 0)
        TX4_write2buff((u8)*text++);

    return FS_DTU_OK;
}

/**
 * @brief  设置 MQTT 是否已经连接
 *
 * @param  ready 1 表示已连接，0 表示未连接
 *
 * @note   从“未连接”变为“已连接”时，会重新开始心跳计时。
 */
void FS_DTU_SetMqttReady(u8 ready)
{
    u8 new_state;

    new_state = ready ? 1 : 0;

    if (new_state && !s_mqtt_ready)
        s_hb_tick = SysTick_GetTick();

    s_mqtt_ready = new_state;
}

/**
 * @brief  查询 MQTT 是否已经连接
 *
 * @return 1 表示已连接，0 表示未连接
 */
u8 FS_DTU_IsMqttReady(void)
{
    return s_mqtt_ready;
}
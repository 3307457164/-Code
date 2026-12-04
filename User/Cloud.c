/**
 * @file    Cloud.c
 * @brief   云端命令分发与状态上报实现。
 *
 * 当前业务流程：
 *   1. 从 FS_DTU 获取完整 ASCII 命令；
 *   2. 处理运行控制、状态查询、遥测查询和参数读写；
 *   3. 运行控制等待状态机返回结果，其他查询直接生成响应；
 *   4. 回复 ACK，并按需延迟上报状态、TELEM 或 CFG。
 */

#include "Cloud.h"
#include "Debug.h"
#include "FS_DTU.h"
#include "Logic.h"
#include "StateMachine.h"
#include "SysTick.h"
#include "EmergencyStop.h"
#include "Motor.h"
#include <string.h>

#define CLOUD_PENDING_TIMEOUT_MS    500u
#define CLOUD_STATUS_AFTER_ACK_MS   1000u
#define CLOUD_TELEM_TIMEOUT_MS      1200u
#define CLOUD_RUN_REPORT_MS         1000u
#define CLOUD_ARG_MAX               40

static u8  s_pending;
static u16 s_pending_seq;
static u16 s_pending_tick;

static u8  s_status_req;
static u8  s_status_req_force;
static u16 s_status_req_tick;
static u16 s_run_report_tick;
static char s_last_status[12];

static u8  s_telem_pending;
static u8  s_telem_wait_start;
static u8  s_telem_valid;
static u16 s_telem_ack_tick;
static u16 s_telem_tick;
static Motor_Telemetry_t s_telem_data;

static u8  s_cfg_pending;
static u16 s_cfg_tick;

/**
 * @brief  把命令字符串转换为云端专用事件。
 *
 * @param  cmd 命令字符串
 *
 * @return 对应事件，未知命令返回 EVENT_NONE
 */
static u8 Cloud_EventForCommand(const char *cmd)
{
    if (strcmp(cmd, "OPEN") == 0)
        return EVENT_CLOUD_OPEN;
    if (strcmp(cmd, "CLOSE") == 0)
        return EVENT_CLOUD_CLOSE;
    if (strcmp(cmd, "STOP") == 0)
        return EVENT_CLOUD_STOP;
    return EVENT_NONE;
}

/**
 * @brief  检查命令是否允许在当前状态执行。
 *
 * @param  cmd 命令字符串
 *
 * @return 1=允许投递，0=拒绝
 */
static u8 Cloud_CommandCanStart(const char *cmd)
{
    if (strcmp(cmd, "OPEN") == 0)
        return Logic_CanStartDirection(1);

    if (strcmp(cmd, "CLOSE") == 0)
        return Logic_CanStartDirection(2);

    if (strcmp(cmd, "STOP") == 0)
        return Logic_IsRunning();

    return 0;
}

/**
 * @brief  把应用状态快照转换为云端状态名称。
 *
 * @param  st 应用状态快照
 *
 * @return 状态名称字符串
 */
static const char *Cloud_StatusName(const Logic_StatusSnapshot_t *st)
{
    if (st->emergency)
        return "ESTOP";

    if (st->state == LOGIC_STATE_RUNNING)
    {
        if (st->direction == 1)
            return "OPENING";
        if (st->direction == 2)
            return "CLOSING";
        return "STOPPED";
    }

    if (st->state == LOGIC_STATE_WORK)
    {
        if (st->license_locked)
            return "LOCKED";
        if (st->upper_limit)
            return "OPENED";
        if (st->lower_limit)
            return "CLOSED";
        return "STOPPED";
    }

    if (st->state == LOGIC_STATE_SETUP)
        return "SETUP";
    if (st->state == LOGIC_STATE_LEARN)
        return "LEARN";
    if (st->state == LOGIC_STATE_JOG)
        return "JOG";
    if (st->state == LOGIC_STATE_MEMORY)
        return "CALIBRATING";

    return "UNKNOWN";
}

static u8 Cloud_AppendFloatField(char *out, u8 *pos, const char *name,
                                 float value, u8 frac_digits);
static u8 Cloud_AppendChar(char *out, u8 *pos, char ch);
static u8 Cloud_AppendUInt(char *out, u8 *pos, u16 value);

/**
 * @brief  生成状态帧的位置和速度参数。
 *
 * @param  out     输出缓冲区
 * @param  max_len 输出缓冲区长度
 * @param  st      应用状态快照
 *
 * @note   位置统一为门体百分比；位置无效时输出 POS=NA。
 */
static void Cloud_BuildStatusArg(char *out, u8 max_len,
                                 const Logic_StatusSnapshot_t *st)
{
    u8 pos = 0;

    if (max_len < 20)
    {
        out[0] = 0;
        return;
    }

    if (!st->position_valid)
    {
        (void)strcpy(out, "POS=NA");
        pos = 6;
    }
    else if (!Cloud_AppendFloatField(out, &pos, "POS",
                                     (float)st->position_x10 * 0.1f, 1))
    {
        out[0] = 0;
        return;
    }

    if (!Cloud_AppendChar(out, &pos, ';') ||
        !Cloud_AppendChar(out, &pos, 'S') ||
        !Cloud_AppendChar(out, &pos, 'P') ||
        !Cloud_AppendChar(out, &pos, 'D') ||
        !Cloud_AppendChar(out, &pos, '=') ||
        !Cloud_AppendUInt(out, &pos, st->speed_hz))
    {
        out[0] = 0;
        return;
    }
    out[pos] = 0;
}

/**
 * @brief 向 ASCII 参数字符串追加一个字符
 */
static u8 Cloud_AppendChar(char *out, u8 *pos, char ch)
{
    if (*pos >= (CLOUD_ARG_MAX - 1))
        return 0;

    out[(*pos)++] = ch;
    return 1;
}

/**
 * @brief 向 ASCII 参数字符串追加无符号整数
 */
static u8 Cloud_AppendUInt(char *out, u8 *pos, u16 value)
{
    char tmp[5];
    u8 n = 0;

    do
    {
        tmp[n++] = (char)('0' + (value % 10));
        value /= 10;
    } while (value != 0 && n < sizeof(tmp));

    while (n != 0)
    {
        if (!Cloud_AppendChar(out, pos, tmp[--n]))
            return 0;
    }
    return 1;
}

/**
 * @brief 按键值读写当前模式的一项配置
 * @param key 0=UD 1=DD 2=US 3=DS 4=RS
 * @param value 写入值，读取时忽略
 * @param write 1=写入 0=读取
 */
static u16 Cloud_ConfigAccess(u8 key, u16 value, u8 write)
{
    if (g_control_mode == CONTROL_ENCODER)
    {
        switch (key)
        {
        case 0: if (write) g_slow_up_dist = (u8)value; return g_slow_up_dist;
        case 1: if (write) g_slow_dn_dist = (u8)value; return g_slow_dn_dist;
        case 2: if (write) g_slow_up_spd = (u8)value; return g_slow_up_spd;
        case 3: if (write) g_slow_dn_spd = (u8)value; return g_slow_dn_spd;
        case 4: if (write) g_run_spd = (u8)value; return g_run_spd;
        default: return 0;
        }
    }

    switch (key)
    {
    case 0: if (write) g_limit_slow_up_cm = value; return g_limit_slow_up_cm;
    case 1: if (write) g_limit_slow_dn_cm = value; return g_limit_slow_dn_cm;
    case 2: if (write) g_limit_slow_up_spd = (u8)value; return g_limit_slow_up_spd;
    case 3: if (write) g_limit_slow_dn_spd = (u8)value; return g_limit_slow_dn_spd;
    case 4: if (write) g_limit_run_spd = (u8)value; return g_limit_run_spd;
    default: return 0;
    }
}

/**
 * @brief 把两位配置键转换为内部编号
 */
static u8 Cloud_CfgKey2(char a, char b)
{
    if (a == 'U' && b == 'D') return 0;
    if (a == 'D' && b == 'D') return 1;
    if (a == 'U' && b == 'S') return 2;
    if (a == 'D' && b == 'S') return 3;
    if (a == 'R' && b == 'S') return 4;
    return 0xFF;
}

/**
 * @brief 校验缓行距离是否为菜单允许档位
 */
static u8 Cloud_DistanceValid(u16 value)
{
    if (value == 20)
        return 1;
    if (value >= 25 && value <= 50 && (value % 5) == 0)
        return 1;
    if (value >= 60 && value <= 100 && (value % 10) == 0)
        return 1;
    return 0;
}

/**
 * @brief 校验速度是否为 20~100、步进 10 的档位
 */
static u8 Cloud_SpeedValid(u16 value)
{
    return (value >= 20 && value <= 100 && (value % 10) == 0) ? 1 : 0;
}

/**
 * @brief 解析 SET_CFG 的“两位键=整数”参数
 */
static u8 Cloud_ParseSetCfg(const char *arg, u8 *key, u16 *value)
{
    u16 v = 0;
    u8 n = 0;

    if (arg == 0 || arg[0] == 0 || arg[1] == 0 || arg[2] != '=')
        return 0;
    *key = Cloud_CfgKey2(arg[0], arg[1]);
    if (*key == 0xFF)
        return 0;

    arg += 3;
    while (*arg >= '0' && *arg <= '9' && n < 3)
    {
        v = (u16)(v * 10u + (u16)(*arg - '0'));
        n++;
        arg++;
    }

    if (*arg != 0 || n == 0 || value == 0)
        return 0;

    *value = v;
    return 1;
}

/**
 * @brief 构造五项配置响应，例如 UD=30;DD=30;US=30;DS=30;RS=60
 */
static void Cloud_BuildCfgArg(char *out)
{
    u8 pos = 0;
    u8 key;

    for (key = 0; key < 5; key++)
    {
        out[pos++] = (key < 4) ? ((key & 1) ? 'D' : 'U') : 'R';
        out[pos++] = (key < 2) ? 'D' : 'S';
        out[pos++] = '=';
        (void)Cloud_AppendUInt(out, &pos, Cloud_ConfigAccess(key, 0, 0));
        if (key < 4)
            out[pos++] = ';';
    }
    out[pos] = 0;
}

/**
 * @brief 追加 name=value 固定小数位字段
 */
static u8 Cloud_AppendFloatField(char *out, u8 *pos, const char *name,
                                 float value, u8 frac_digits)
{
    u16 scale;
    u16 scaled;
    u16 whole;
    u16 frac;

    if (value < 0.0f)
        value = -value;

    scale = (frac_digits == 2) ? 100 : 10;
    scaled = (u16)(value * (float)scale + 0.5f);
    whole = scaled / scale;
    frac = scaled % scale;

    while (*name)
    {
        if (!Cloud_AppendChar(out, pos, *name++))
            return 0;
    }
    if (!Cloud_AppendChar(out, pos, '=') ||
        !Cloud_AppendUInt(out, pos, whole) ||
        !Cloud_AppendChar(out, pos, '.'))
        return 0;

    if (frac_digits == 2 && frac < 10)
    {
        if (!Cloud_AppendChar(out, pos, '0'))
            return 0;
    }
    return Cloud_AppendUInt(out, pos, frac);
}

/**
 * @brief 构造 TELEM 参数：V=母线电压;I=|Iq|;P=输出功率
 */
static void Cloud_BuildTelemetryArg(char *out,
                                    const Motor_Telemetry_t *telem,
                                    u8 valid)
{
    u8 pos = 0;

    if (!valid)
    {
        (void)strcpy(out, "V=NA;I=NA;P=NA;T=NA");
        return;
    }

    if (!Cloud_AppendFloatField(out, &pos, "V", telem->vbus, 1) ||
        !Cloud_AppendChar(out, &pos, ';') ||
        !Cloud_AppendFloatField(out, &pos, "I", telem->iq, 2) ||
        !Cloud_AppendChar(out, &pos, ';') ||
        !Cloud_AppendFloatField(out, &pos, "P", telem->output_power, 1) ||
        !Cloud_AppendChar(out, &pos, ';') ||
        !Cloud_AppendFloatField(out, &pos, "T", telem->ntc_temp, 1))
    {
        (void)strcpy(out, "V=NA;I=NA;P=NA;T=NA");
        return;
    }

    out[pos] = 0;
}

/**
 * @brief 受理一次遥测查询并立即回复 ACK
 */
static void Cloud_StartTelemetry(u16 seq)
{
    u16 now = SysTick_GetTick();

    s_telem_pending = 1;
    s_telem_wait_start = 1;
    s_telem_valid = 0;
    s_telem_ack_tick = now;
    s_telem_tick = now;
    (void)FS_DTU_SendAck(seq, "OK");
}

/**
 * @brief 推进一次遥测读取并延迟上报
 */
static void Cloud_ServiceTelemetry(void)
{
    char arg[24];
    u16 now;
    u8 failed = 0;

    if (!s_telem_pending)
        return;

    now = SysTick_GetTick();

    if (!s_telem_valid)
    {
        if (s_telem_wait_start)
        {
            if (Motor_AsyncReadTelemetry())
            {
                s_telem_wait_start = 0;
                s_telem_tick = now;
            }
            else if ((u16)(now - s_telem_ack_tick) >= CLOUD_TELEM_TIMEOUT_MS)
            {
                failed = 1;
            }
        }
        else if (Motor_AsyncPollTelemetry(&s_telem_data))
        {
            s_telem_valid = 1;
        }
        else if (!Motor_AsyncBusy())
        {
            failed = 1;
        }

        if (!s_telem_wait_start && !s_telem_valid &&
            (u16)(now - s_telem_tick) >= CLOUD_TELEM_TIMEOUT_MS)
            failed = 1;
    }

    if ((!s_telem_valid && !failed) ||
        (u16)(now - s_telem_ack_tick) < CLOUD_STATUS_AFTER_ACK_MS)
        return;

    Cloud_BuildTelemetryArg(arg, &s_telem_data, s_telem_valid);
    (void)FS_DTU_SendStatus("TELEM", arg);
    s_status_req = 1;
    s_status_req_force = 0;
    s_status_req_tick = now;
    s_telem_pending = 0;
    s_telem_wait_start = 0;
    s_telem_valid = 0;
}

/**
 * @brief 校验并保存一项云端配置
 */
static u8 Cloud_SetConfig(const char *arg)
{
    u8 key;
    u16 value;
    u16 height;

    if (!Cloud_ParseSetCfg(arg, &key, &value))
        return 0;

    if (key < 2)
    {
        height = (g_control_mode == CONTROL_ENCODER) ?
                 g_door_height_cm : g_limit_door_height_cm;
        if (!Cloud_DistanceValid(value) || value > height)
            return 0;
    }
    else if (!Cloud_SpeedValid(value))
        return 0;

    (void)Cloud_ConfigAccess(key, value, 1);
    Param_Save();
    return 1;
}

/**
 * @brief 受理 GET_CFG，延迟上报当前配置
 */
static void Cloud_StartConfigQuery(u16 seq)
{
    s_cfg_pending = 1;
    s_cfg_tick = SysTick_GetTick();
    (void)FS_DTU_SendAck(seq, "OK");
}

/**
 * @brief 推进 GET_CFG 的延迟响应
 */
static void Cloud_ServiceConfigQuery(void)
{
    char arg[CLOUD_ARG_MAX];

    if (!s_cfg_pending)
        return;
    if ((u16)(SysTick_GetTick() - s_cfg_tick) < CLOUD_STATUS_AFTER_ACK_MS)
        return;

    Cloud_BuildCfgArg(arg);
    (void)FS_DTU_SendStatus("CFG", arg);
    s_status_req = 1;
    s_status_req_force = 0;
    s_status_req_tick = SysTick_GetTick();
    s_cfg_pending = 0;
}

/**
 * @brief  立即读取并发送当前状态。
 */
static void Cloud_SendStatus(const Logic_StatusSnapshot_t *st, const char *name)
{
    char arg[20];

    Cloud_BuildStatusArg(arg, sizeof(arg), st);
    (void)FS_DTU_SendStatus(name, arg);

    (void)strcpy(s_last_status, name);
}

/**
 * @brief 根据状态变化决定是否自动发送状态
 *
 * @param force 1=强制发送，0=仅自动上报门机运行状态变化
 */
static void Cloud_ReportStatus(u8 force)
{
    Logic_StatusSnapshot_t st;
    const char *name;
    u8 auto_report;
    u8 periodic_report;
    u16 now;

    Logic_GetStatusSnapshot(&st);
    name = Cloud_StatusName(&st);
    auto_report = (st.emergency ||
                   st.state == LOGIC_STATE_WORK ||
                   st.state == LOGIC_STATE_RUNNING) ? 1 : 0;
    periodic_report = 0;
    now = SysTick_GetTick();

    if (st.state == LOGIC_STATE_RUNNING)
    {
        if ((u16)(now - s_run_report_tick) >= CLOUD_RUN_REPORT_MS)
        {
            s_run_report_tick = now;
            periodic_report = 1;
        }
    }
    else
    {
        s_run_report_tick = now;
    }

    if (force || periodic_report ||
        (auto_report && strcmp(s_last_status, name) != 0))
    {
        Cloud_SendStatus(&st, name);
    }
}

/**
 * @brief 请求延迟上报状态
 * @param force 1=强制回复，0=仅在门机运行状态变化时回复
 */
static void Cloud_RequestStatus(u8 force)
{
    s_status_req = 1;
    s_status_req_force = force ? 1 : 0;
    s_status_req_tick = SysTick_GetTick();
}

/**
 * @brief  处理延迟状态请求。
 *
 * @note   与 ACK 或上一帧间隔一定时间，避免模块合并连续帧。
 */
static void Cloud_ServiceStatusRequest(void)
{
    if (!s_status_req)
        return;

    if ((u16)(SysTick_GetTick() - s_status_req_tick) <
        CLOUD_STATUS_AFTER_ACK_MS)
    {
        return;
    }

    s_status_req = 0;
    Cloud_ReportStatus(s_status_req_force);
}

/**
 * @brief  等待并处理上一条云端命令的执行结果。
 */
static void Cloud_HandlePending(void)
{
    u8 result;

    if (!s_pending)
        return;

    result = Logic_TakeCloudResult();
    if (result == CLOUD_RESULT_NONE)
    {
        if (EmergencyStop_IsLatched() ||
            (u16)(SysTick_GetTick() - s_pending_tick) >= CLOUD_PENDING_TIMEOUT_MS)
        {
            result = CLOUD_RESULT_REJECT;
        }
        else
        {
            return;
        }
    }

    if (result == CLOUD_RESULT_OK)
    {
        (void)FS_DTU_SendAck(s_pending_seq, "OK");
        Cloud_RequestStatus(0);
    }
    else if (result == CLOUD_RESULT_REJECT)
    {
        (void)FS_DTU_SendAck(s_pending_seq, "REJECT");
    }

    s_pending = 0;
}

/**
 * @brief  获取并处理所有已解析的云端命令。
 */
static void Cloud_HandleCommands(void)
{
    FS_DTU_Command_t cmd;
    u16 event;

    while (FS_DTU_GetCommand(&cmd))
    {
        if (strcmp(cmd.cmd, "LOCK") == 0 ||
            strcmp(cmd.cmd, "UNLOCK") == 0)
        {
            if (strcmp(cmd.arg, "0") != 0)
            {
                (void)FS_DTU_SendAck(cmd.seq, "REJECT");
                continue;
            }

            Param_SetLicenseUnlocked(strcmp(cmd.cmd, "UNLOCK") == 0);
            (void)FS_DTU_SendAck(cmd.seq, "OK");
            Cloud_RequestStatus(1);
            continue;
        }

        if (s_telem_pending || s_cfg_pending)
        {
            (void)FS_DTU_SendAck(cmd.seq, "BUSY");
            continue;
        }

        if (strcmp(cmd.cmd, "GET_CFG") == 0)
        {
            if (strcmp(cmd.arg, "0") != 0)
            {
                (void)FS_DTU_SendAck(cmd.seq, "REJECT");
                continue;
            }
            if (s_pending || s_status_req)
            {
                (void)FS_DTU_SendAck(cmd.seq, "BUSY");
                continue;
            }
            Cloud_StartConfigQuery(cmd.seq);
            continue;
        }

        if (strcmp(cmd.cmd, "SET_CFG") == 0)
        {
            if (s_pending || s_status_req)
            {
                (void)FS_DTU_SendAck(cmd.seq, "BUSY");
                continue;
            }
            if (!Logic_IsWork() || !Cloud_SetConfig(cmd.arg))
            {
                (void)FS_DTU_SendAck(cmd.seq, "REJECT");
                continue;
            }
            (void)FS_DTU_SendAck(cmd.seq, "OK");
            continue;
        }

        if (strcmp(cmd.arg, "0") != 0)
        {
            (void)FS_DTU_SendAck(cmd.seq, "REJECT");
            continue;
        }

        if (strcmp(cmd.cmd, "GET_STATUS") == 0)
        {
            (void)FS_DTU_SendAck(cmd.seq, "OK");
            Cloud_RequestStatus(1);
            continue;
        }

        if (strcmp(cmd.cmd, "GET_TELEM") == 0)
        {
            if (s_pending || s_status_req)
            {
                (void)FS_DTU_SendAck(cmd.seq, "BUSY");
                continue;
            }
            Cloud_StartTelemetry(cmd.seq);
            continue;
        }

        if (s_pending)
        {
            (void)FS_DTU_SendAck(cmd.seq, "BUSY");
            continue;
        }

        event = Cloud_EventForCommand(cmd.cmd);
        if (event == EVENT_NONE || !Cloud_CommandCanStart(cmd.cmd))
        {
            (void)FS_DTU_SendAck(cmd.seq, "REJECT");
            continue;
        }

        TRACE_LOG(debug_trace2('C', (u8)cmd.cmd[0]));
        (void)Logic_TakeCloudResult();
        if (!EnQueue(&event_queue, (u8)event))
        {
            (void)FS_DTU_SendAck(cmd.seq, "BUSY");
            continue;
        }

        s_pending = 1;
        s_pending_seq = cmd.seq;
        s_pending_tick = SysTick_GetTick();
    }
}

/**
 * @brief  初始化云端命令与状态上报模块。
 */
void Cloud_Init(void)
{
    Logic_StatusSnapshot_t st;

    s_pending = 0;
    s_pending_seq = 0;
    s_pending_tick = 0;
    s_status_req = 0;
    s_status_req_force = 0;
    s_status_req_tick = 0;
    s_run_report_tick = SysTick_GetTick();
    s_telem_pending = 0;
    s_telem_wait_start = 0;
    s_telem_valid = 0;
    s_telem_ack_tick = 0;
    s_telem_tick = 0;
    s_cfg_pending = 0;
    s_cfg_tick = 0;
    Logic_GetStatusSnapshot(&st);
    (void)strcpy(s_last_status, Cloud_StatusName(&st));
    s_status_req = 1;
    s_status_req_force = 1;
    s_status_req_tick = SysTick_GetTick();
    (void)Logic_TakeCloudResult();
}

/**
 * @brief  云端任务，必须在主循环中持续调用。
 */
void Cloud_Task(void)
{
    Cloud_ServiceTelemetry();
    Cloud_HandlePending();
    Cloud_HandleCommands();
    Cloud_ServiceConfigQuery();
    Cloud_ServiceStatusRequest();
    if (!s_pending && !s_status_req && !s_telem_pending && !s_cfg_pending)
        Cloud_ReportStatus(0);
}

/**
 * @file    Cloud.c
 * @brief   云端命令分发与状态上报实现。
 *
 * 当前业务流程：
 *   1. 从 FS_DTU 获取完整 ASCII 命令；
 *   2. 检查命令权限并投递云端专用事件；
 *   3. 等待状态机返回真实执行结果；
 *   4. 回复 ACK，并按需上报状态。
 */

#include "Cloud.h"
#include "FS_DTU.h"
#include "Logic.h"
#include "StateMachine.h"
#include "SysTick.h"
#include "EmergencyStop.h"
#include <string.h>

#define CLOUD_PENDING_TIMEOUT_MS    200u
#define CLOUD_STATUS_RUN_MS         1000u
#define CLOUD_STATUS_AFTER_ACK_MS   1000u

static u8  s_pending;
static u16 s_pending_seq;
static u16 s_pending_tick;

static u16 s_status_tick;
static u8  s_status_req;
static u16 s_status_req_tick;
static char s_last_status[12];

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
    if (strcmp(cmd, "OPEN") == 0 || strcmp(cmd, "CLOSE") == 0)
        return Logic_IsWork();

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

/**
 * @brief  生成状态帧的位置参数。
 *
 * @param  out     输出缓冲区
 * @param  max_len 输出缓冲区长度
 * @param  st      应用状态快照
 *
 * @note   编码器模式输出 POS=x.x；机械模式或位置无效时输出 POS=NA。
 */
static void Cloud_BuildPositionArg(char *out, u8 max_len,
                                   const Logic_StatusSnapshot_t *st)
{
    u16 whole;
    u8 frac;
    u8 n;
    char rev[4];

    if (max_len < 10)
    {
        out[0] = 0;
        return;
    }

    if (!st->position_valid)
    {
        (void)strcpy(out, "POS=NA");
        return;
    }

    whole = (u16)st->position;
    frac = (u8)((st->position - (float)whole) * 10.0f + 0.5f);
    if (frac >= 10)
    {
        whole++;
        frac = 0;
    }

    n = 0;
    do
    {
        rev[n++] = (char)('0' + (whole % 10));
        whole /= 10;
    } while (whole != 0 && n < sizeof(rev));

    out[0] = 'P';
    out[1] = 'O';
    out[2] = 'S';
    out[3] = '=';
    whole = 4;
    while (n != 0)
        out[whole++] = rev[--n];
    out[whole++] = '.';
    out[whole++] = (char)('0' + frac);
    out[whole] = 0;
}

/**
 * @brief  立即读取并发送当前状态。
 */
static void Cloud_SendStatus(void)
{
    Logic_StatusSnapshot_t st;
    const char *name;
    char arg[12];
    u16 now;

    Logic_GetStatusSnapshot(&st);
    name = Cloud_StatusName(&st);
    Cloud_BuildPositionArg(arg, sizeof(arg), &st);
    (void)FS_DTU_SendStatus(name, arg);

    (void)strcpy(s_last_status, name);
    now = SysTick_GetTick();
    s_status_tick = now;
}

/**
 * @brief  根据状态变化和上报周期决定是否发送状态。
 *
 * @param  force 1=强制发送，0=仅在状态变化或 Running 周期到达时发送
 */
static void Cloud_ReportStatus(u8 force)
{
    Logic_StatusSnapshot_t st;
    const char *name;
    u16 now;
    u8 running;

    Logic_GetStatusSnapshot(&st);
    name = Cloud_StatusName(&st);
    running = (st.state == LOGIC_STATE_RUNNING && !st.emergency) ? 1 : 0;
    now = SysTick_GetTick();

    if (force ||
        strcmp(s_last_status, name) != 0 ||
        (running && (u16)(now - s_status_tick) >= CLOUD_STATUS_RUN_MS))
    {
        Cloud_SendStatus();
    }
}

/**
 * @brief  请求在 ACK 发送完成后延迟上报状态。
 */
static void Cloud_RequestStatus(void)
{
    s_status_req = 1;
    s_status_req_tick = SysTick_GetTick();
}

/**
 * @brief  处理延迟状态请求。
 *
 * @note   与 ACK 间隔一定时间，避免模块把连续两帧合并或丢弃。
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
    Cloud_ReportStatus(1);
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
        Cloud_RequestStatus();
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
        if (strcmp(cmd.arg, "0") != 0)
        {
            (void)FS_DTU_SendAck(cmd.seq, "REJECT");
            continue;
        }

        if (strcmp(cmd.cmd, "GET_STATUS") == 0)
        {
            (void)FS_DTU_SendAck(cmd.seq, "OK");
            Cloud_RequestStatus();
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
    s_status_tick = 0;
    s_status_req = 0;
    s_status_req_tick = 0;
    Logic_GetStatusSnapshot(&st);
    (void)strcpy(s_last_status, Cloud_StatusName(&st));
    (void)Logic_TakeCloudResult();
}

/**
 * @brief  云端任务，必须在主循环中持续调用。
 */
void Cloud_Task(void)
{
    Cloud_HandlePending();
    Cloud_HandleCommands();
    Cloud_ServiceStatusRequest();
    if (!s_pending && !s_status_req)
        Cloud_ReportStatus(0);
}

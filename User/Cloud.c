/**
 * @file    Cloud.c
 * @brief   Cloud command dispatch and status reporting implementation.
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

static u8 Cloud_CommandCanStart(const char *cmd)
{
    if (strcmp(cmd, "OPEN") == 0 || strcmp(cmd, "CLOSE") == 0)
        return Logic_IsWork();

    if (strcmp(cmd, "STOP") == 0)
        return Logic_IsRunning();

    return 0;
}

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

static void Cloud_RequestStatus(void)
{
    s_status_req = 1;
    s_status_req_tick = SysTick_GetTick();
}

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

void Cloud_Task(void)
{
    Cloud_HandlePending();
    Cloud_HandleCommands();
    Cloud_ServiceStatusRequest();
    if (!s_pending && !s_status_req)
        Cloud_ReportStatus(0);
}

#include "StateMachine.h"
#include "Debug.h"
#include "StateMachine_Work.h"
#include "StateMachine_Setup.h"
#include "StateMachine_Running.h"
#include "StateMachine_Learn.h"
#include "Param.h"
#include "LimitOutput.h"
#include <stdio.h>

#define EVENT_QUEUE_SIZE 16
Queue_t event_queue;
static AppEvent_t event_buf[EVENT_QUEUE_SIZE]; 

/* ── 全局当前状态 ── */
static AppState_t g_cur_state;
static u8 s_cloud_result;
static float s_last_position;
static u8 s_last_position_valid;

#if APP_LOG_ENABLE

/**
 * @brief 编码器状态枚举转中文名（日志用）
 */
static const char *SM_StateName(u8 s)
{
    switch (s)
    {
    case STATE_WORK:    return "工作";
    case STATE_RUNNING: return "运行中";
    case STATE_SETUP:   return "设置";
    case STATE_LEARN:   return "遥控配对";
    default:            return "未知状态";
    }
}

/**
 * @brief 应用事件转中文名（日志用）
 */
static const char *SM_EventName(u8 e)
{
    switch (e)
    {
    case EVENT_UP:          return "上键";
    case EVENT_DOWN:        return "下键";
    case EVENT_BACK:      return "返回键";
    case EVENT_CONFIRM:     return "确认键";
    case EVENT_CONFIRM_LONG:    return "确认长按";
    case EVENT_UP_PRESS:    return "上键按下";
    case EVENT_DOWN_PRESS:  return "下键按下";
    case EVENT_UP_LONG:     return "上键长按";
    case EVENT_UP_RELEASE:  return "上键松开";
    case EVENT_DOWN_RELEASE: return "下键松开";
    case EVENT_DOWN_LONG:   return "下键长按";
    case EVENT_RUN_COMPLETE:    return "运行完成";
    case EVENT_PASSWORD_OK:     return "密码通过";
    case EVENT_CAMERA_OBSTACLE: return "摄像头障碍";
    default:                    return "其它事件";
    }
}

#endif

/* ── 转换表 ── */
const TransItem_t code g_trans_table[] = {
    /* ──── Work 态 ──── */
    {STATE_WORK,    EVENT_UP,           Work_OnKeyUp},
    {STATE_WORK,    EVENT_DOWN,         Work_OnKeyDown},
    {STATE_WORK,    EVENT_UP_PRESS,     Work_OnKeyUp},
    {STATE_WORK,    EVENT_DOWN_PRESS,   Work_OnKeyDown},
    {STATE_WORK,    EVENT_BACK,       Work_OnReturn},
    {STATE_WORK,    EVENT_CONFIRM,      Work_OnConfirm},
    {STATE_WORK,    EVENT_PASSWORD_OK,      Work_OnPwdOk},
    {STATE_WORK,    EVENT_CONFIRM_LONG,     Work_OnConfirmLong},
    {STATE_WORK,    EVENT_CLOUD_OPEN,       Work_OnKeyUp},
    {STATE_WORK,    EVENT_CLOUD_CLOSE,      Work_OnKeyDown},

    /* ──── Running 态 ──── */
    {STATE_RUNNING, EVENT_BACK,       Running_OnReturn},
    {STATE_RUNNING, EVENT_RUN_COMPLETE,     Running_OnComplete},
    {STATE_RUNNING, EVENT_UP,           Running_StartOpen},
    {STATE_RUNNING, EVENT_DOWN,         Running_StartClose},
    {STATE_RUNNING, EVENT_UP_PRESS,     Running_StartOpen},
    {STATE_RUNNING, EVENT_DOWN_PRESS,   Running_StartClose},
    {STATE_RUNNING, EVENT_CLOUD_STOP,    Running_OnCloudStop},
    {STATE_RUNNING, EVENT_CLOUD_OPEN,    Running_StartOpen},
    {STATE_RUNNING, EVENT_CLOUD_CLOSE,   Running_StartClose},

    /* ──── Setup 态 ──── */
    {STATE_SETUP,   EVENT_UP,           Setup_OnKeyUp},
    {STATE_SETUP,   EVENT_DOWN,         Setup_OnKeyDown},
    {STATE_SETUP,   EVENT_CONFIRM,      Setup_OnConfirm},
    {STATE_SETUP,   EVENT_BACK,       Setup_OnBack},
    {STATE_SETUP,   EVENT_CONFIRM_LONG,     Setup_OnSaveLong},
    {STATE_SETUP,   EVENT_UP_PRESS,     Setup_JogUp},
    {STATE_SETUP,   EVENT_DOWN_PRESS,   Setup_JogDn},
    {STATE_SETUP,   EVENT_UP_RELEASE,   Setup_JogStop},
    {STATE_SETUP,   EVENT_DOWN_RELEASE, Setup_JogStop},
    {STATE_SETUP,   EVENT_UP_LONG,       Setup_OnKeyUpLong},
    {STATE_SETUP,   EVENT_DOWN_LONG,     Setup_OnKeyDownLong},

    /* ──── Learn 态 ──── */
    {STATE_LEARN,   EVENT_UP,           Learn_OnKeyUp},
    {STATE_LEARN,   EVENT_DOWN,         Learn_OnKeyDown},
    {STATE_LEARN,   EVENT_CONFIRM,      Learn_OnConfirm},
    {STATE_LEARN,   EVENT_BACK,       Learn_OnBack},
    {STATE_LEARN,   EVENT_CONFIRM_LONG,     Learn_OnConfirmLong},   /* 配对列表：长按确认删除 */
};

/* 进入函数表：下标 = 状态枚举值；0 = 无进入动作
 * 必须放 code 区！函数指针数组放 xdata 一样会掉进"不初始化"的坑 */
StateEntry_t code g_state_entry[] = {
    Work_Entry,        /* STATE_WORK    = 0 */
    Running_Entry,     /* STATE_RUNNING = 1 */
    Setup_Init,        /* STATE_SETUP   = 2 */
    Learn_Init,        /* STATE_LEARN   = 3 */
};

#define TRANS_TABLE_SIZE  (sizeof(g_trans_table) / sizeof(g_trans_table[0]))
#define ENC_LIMIT_ON_DEG   1.0f   /* 误差进入 1.0° 时置为到位 */
#define ENC_LIMIT_OFF_DEG  1.3f   /* 误差超过 1.3° 时解除到位 */

static u8 SM_AngleAtLimit(float raw, float target, u8 was_active)
{
    float d = raw - target;
    float limit;

    if (d > 180.0f)
        d -= 360.0f;
    else if (d < -180.0f)
        d += 360.0f;

    if (d < 0.0f)
        d = -d;

    limit = was_active ? ENC_LIMIT_OFF_DEG : ENC_LIMIT_ON_DEG;
    return (d <= limit) ? 1 : 0;
}

u8 SM_TakeCloudResult(void)
{
    u8 result = s_cloud_result;

    s_cloud_result = CLOUD_RESULT_NONE;
    return result;
}
void SM_UpdateEncoderLimitOutput(float raw)
{
    u8 upper_active;
    u8 lower_active;

    LimitOutput_GetState(&upper_active, &lower_active);

    upper_active = g_enc_lim_up_set ? SM_AngleAtLimit(raw, g_lim_up, upper_active) : 0;
    lower_active = g_enc_lim_dn_set ? SM_AngleAtLimit(raw, g_lim_dn, lower_active) : 0;
    LimitOutput_Update(upper_active, lower_active);
}
/**
 * @brief 初始化公共事件队列
 */
void SM_QueueInit(void)
{
    Queue_Init(&event_queue, (u8 *)event_buf, EVENT_QUEUE_SIZE);
}

/* 进入指定状态：统一触发进入动作（新状态必须非空） */
static void SM_EnterState(AppState_t state)
{
    if (g_state_entry[state])
        g_state_entry[state]();
}

/* ── 初始化 ── */
/* ── 读当前状态（供 Work/Running 实时刷新函数判断用） ── */
AppState_t SM_GetState(void)
{
    return g_cur_state;
}

void SM_Init(void)
{
    SM_QueueInit();
    Running_Reset();
    s_cloud_result = CLOUD_RESULT_NONE;
    s_last_position = 0.0f;
    s_last_position_valid = 0;
    g_cur_state = STATE_WORK;   /* 未标定由 Work 常驻警告提示，不强制进 Setup */
    SM_EnterState(g_cur_state);
}

/* ── 调度引擎 ── */
/* 引擎：从队列取一个事件再查表 */
void SM_Run(void)
{
    AppEvent_t event;
    u8 i;

    if (! Dequeue(&event_queue,(u8*)&event))return;//取事件出来执行
    if (event == EVENT_NONE) return;

    for (i = 0; i < TRANS_TABLE_SIZE; i++)
    {
        if (g_trans_table[i].cur_state == g_cur_state && g_trans_table[i].event == event)
        {
            AppState_t new_state = g_trans_table[i].action();//C隐式写法 等价于new_state = (*(g_trans_table[i].action))();   /* 显式版 */
            APP_LOG(printf("状态 %s -> %s (事件:%s)\r\n",
               SM_StateName(g_cur_state), SM_StateName(new_state),
               SM_EventName(event)));
            if (new_state != g_cur_state)//状态改变
            {
                g_cur_state = new_state;
                SM_EnterState(g_cur_state);
            }
            if (event == EVENT_CLOUD_OPEN || event == EVENT_CLOUD_CLOSE)
                s_cloud_result = (new_state == STATE_RUNNING) ?
                                 CLOUD_RESULT_OK : CLOUD_RESULT_REJECT;
            else if (event == EVENT_CLOUD_STOP)
            {
                s_cloud_result = (new_state == STATE_WORK) ?
                                 CLOUD_RESULT_OK : CLOUD_RESULT_REJECT;
            }
            return;
        }
    }

    /* 转换表里没有这条事件：被丢掉（调试用） */
    if (event == EVENT_CLOUD_OPEN ||
        event == EVENT_CLOUD_CLOSE ||
        event == EVENT_CLOUD_STOP)
    {
        s_cloud_result = CLOUD_RESULT_REJECT;
    }

    if (event != EVENT_UP_PRESS && event != EVENT_DOWN_PRESS &&
        event != EVENT_UP_RELEASE && event != EVENT_DOWN_RELEASE &&
        event != EVENT_UP_LONG && event != EVENT_DOWN_LONG)
        APP_LOG(printf("事件 %s 在 %s 态无处理\r\n", SM_EventName(event), SM_StateName(g_cur_state)));
}

void SM_Refresh_100ms(void)//100ms 心跳：Work/Running 态发起一次异步读（不阻塞主循环
{
    if (g_cur_state == STATE_WORK || g_cur_state == STATE_RUNNING)
        Motor_AsyncReadPos();
}

/* 主循环每圈调用：推进异步读，读完成即刷新角度显示 */
void SM_Poll(void)
{
    float raw;

    if (g_cur_state != STATE_WORK && g_cur_state != STATE_RUNNING)
        return;

    if (Motor_AsyncPollPos(&raw))
    {
        s_last_position = raw;
        s_last_position_valid = 1;
        SM_UpdateEncoderLimitOutput(raw);
        Work_ShowAngle(raw);
        Running_OnPosUpdate(raw);   /* 新增：喂给 Running 做到位判断 */
    }
}

u8 SM_GetLastPosition(float *pos)
{
    if (!s_last_position_valid)
        return 0;
    if (pos)
        *pos = s_last_position;
    return 1;
}

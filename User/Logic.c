#include "Logic.h"
#include "LimitOutput.h"
#include "EmergencyStop.h"
#include "Key.h"
#include "OLED.h"

#define ESTOP_TITLE_CN  "紧急停止"
#define ESTOP_HOLD_CN   "长按确认"


static u16 g_pos_tick;
static u8  g_emergency_stopped;
static u16 g_emergency_release_tick;
static u16 g_emergency_confirm_tick;
static u8  g_emergency_released_shown;
static u16 g_anim_tick;
static u16 g_statemachine_tick;

/**
 * @brief App 初始化函数指针类型
 */
typedef void (*AppInit)(void);
typedef void (*AppRun)(void);

/**
 * @brief App 运行函数指针类型
 */

static void Logic_ClearEventQueue(void)
{
    AppEvent_t event;

    while (Dequeue(&event_queue, (u8 *)&event));
}

static void Logic_EmergencyDraw(u8 released)
{
    OLED_Clear();
    OLED_ShowImage(48, 0, 32, 32, EmergencyStopIcon);

    if (g_lang_cn)
    {
        OLED_ShowString(32, 32, (char *)ESTOP_TITLE_CN, OLED_8X16);
        OLED_ShowString(32, 48, (char *)ESTOP_HOLD_CN, OLED_8X16);
    }
    else
    {
        OLED_ShowString(40, 32, (char *)"E-STOP", OLED_8X16);
        OLED_ShowString(12, 48,
                        (char *)(released ? "HOLD OK RESET" : "RELEASE ESTOP"),
                        OLED_8X16);
    }

    OLED_UpdateArea(0, 0, 128, 64);
}

static void Logic_EmergencyEnter(void)
{
    g_emergency_stopped = 1;

    LRunning_PositionStop();
    Motor_EmergencyStop();
    Logic_ClearEventQueue();
    Key_ClearAll();

    g_emergency_release_tick = SysTick_GetTick();
    g_emergency_confirm_tick = g_emergency_release_tick;
    g_emergency_released_shown = 0;
    Logic_EmergencyDraw(0);
}

static void Logic_EmergencyReinit(void)
{
    EmergencyStop_ClearLatch();
    Logic_ClearEventQueue();
    Key_ClearAll();
    g_emergency_stopped = 0;
    Logic_Init();
}

static void Logic_EmergencyRun(void)
{
    u16 now;

    if (!g_emergency_stopped)
        Logic_EmergencyEnter();

    Logic_ClearEventQueue();

    if (EmergencyStop_IsInputActive())
    {
        g_emergency_release_tick = SysTick_GetTick();
        g_emergency_confirm_tick = g_emergency_release_tick;
        if (g_emergency_released_shown)
        {
            g_emergency_released_shown = 0;
            Logic_EmergencyDraw(0);
        }
        return;
    }

    now = SysTick_GetTick();
    if ((u16)(now - g_emergency_release_tick) < 200u)
        return;

    if (!g_emergency_released_shown)
    {
        g_emergency_released_shown = 1;
        Logic_EmergencyDraw(1);
    }

    if (!EmergencyStop_IsConfirmHeld())
    {
        g_emergency_confirm_tick = now;
        return;
    }

    if ((u16)(now - g_emergency_confirm_tick) >= 2000u)
        Logic_EmergencyReinit();
}

/**
 * @brief 编码器模式初始化
 */
static void EncoderApp_Init(void)
{
    SM_Init();
}

/**
 * @brief 限位开关模式初始化
 */
static void LimitApp_Init(void)
{
    LSM_Init();
}

/**
 * @brief 编码器模式运行逻辑
 */
static void EncoderApp_Run(void)
{
    if (SysTick_Timeout(&g_pos_tick, TASK_POS_100MS))
    {
        SM_Refresh_100ms();
    }

    if (SysTick_Timeout(&g_anim_tick, TASK_ANIM_8MS))
    {
        Setup_AnimTick();
        Work_AnimTick();
        Learn_AnimTick();
    }

    if (SysTick_Timeout(&g_statemachine_tick, TASK_SM_5MS))
    {
        SM_Run();
    }

    SM_Poll();
}

/**
 * @brief 限位开关模式运行逻辑
 */
static void LimitApp_Run(void)
{
    if (SysTick_Timeout(&g_anim_tick, TASK_ANIM_8MS))
    {
        LSM_Tick();
    }

    if (SysTick_Timeout(&g_statemachine_tick, TASK_SM_5MS))
    {
        LSM_Run();
    }
}

/**
 * @brief App 初始化函数指针表，下标对应 CONTROL_ENCODER/CONTROL_LIMIT
 */
const AppInit code g_app_init[] = {
    EncoderApp_Init,   /* CONTROL_ENCODER */
    LimitApp_Init,     /* CONTROL_LIMIT   */
};

/**
 * @brief App 运行函数指针表，下标对应 CONTROL_ENCODER/CONTROL_LIMIT
 */
const AppRun code g_app_run[] = {
    EncoderApp_Run,    /* CONTROL_ENCODER */
    LimitApp_Run,      /* CONTROL_LIMIT   */
};

/**
 * @brief 根据当前控制模式初始化对应 App

 */
void Logic_Init(void)
{
    g_pos_tick = 0;
    g_anim_tick = 0;
    g_statemachine_tick = 0;
		SM_QueueInit();   /* 先初始化公共事件队列，编码器/限位都要用 */
    g_emergency_stopped = 0;
    LimitOutput_Init();
    g_app_init[g_control_mode]();
}


/**
 * @brief 运行当前控制模式对应的 App 逻辑
 */
void Logic_Run(void)
{
    if (EmergencyStop_IsLatched() || g_emergency_stopped)
    {
        Logic_EmergencyRun();
        return;
    }

    g_app_run[g_control_mode]();
}

/**
 * @brief  获取当前应用只读状态快照
 * @param  snapshot 输出快照，不能为空
 */
void Logic_GetStatusSnapshot(Logic_StatusSnapshot_t *snapshot)
{
    float raw_pos;
    u8 upper;
    u8 lower;

    if (snapshot == 0)
        return;

    snapshot->mode = g_control_mode;
    snapshot->state = LOGIC_STATE_UNKNOWN;
    snapshot->emergency = (EmergencyStop_IsLatched() ||
                           g_emergency_stopped) ? 1 : 0;
    snapshot->direction = 0;
    snapshot->position_valid = 0;
    snapshot->position = 0.0f;
    snapshot->upper_limit = 0;
    snapshot->lower_limit = 0;

    LimitOutput_GetState(&upper, &lower);
    snapshot->upper_limit = upper;
    snapshot->lower_limit = lower;

    if (snapshot->emergency)
    {
        snapshot->state = LOGIC_STATE_ESTOP;
        return;
    }

    if (g_control_mode == CONTROL_ENCODER)
    {
        switch (SM_GetState())
        {
        case STATE_WORK:
            snapshot->state = LOGIC_STATE_WORK;
            break;
        case STATE_RUNNING:
            snapshot->state = LOGIC_STATE_RUNNING;
            snapshot->direction = Running_GetMode();
            break;
        case STATE_SETUP:
            snapshot->state = LOGIC_STATE_SETUP;
            break;
        case STATE_LEARN:
            snapshot->state = LOGIC_STATE_LEARN;
            break;
        default:
            break;
        }

        if (SM_GetLastPosition(&raw_pos))
        {
            snapshot->position = Param_AngleView(raw_pos);
            snapshot->position_valid = 1;
        }
    }
    else
    {
        switch (LSM_GetState())
        {
        case LSM_STATE_WORK:
            snapshot->state = LOGIC_STATE_WORK;
            break;
        case LSM_STATE_RUNNING:
            snapshot->state = LOGIC_STATE_RUNNING;
            snapshot->direction = LRunning_GetMode();
            break;
        case LSM_STATE_SETUP:
            snapshot->state = LOGIC_STATE_SETUP;
            break;
        case LSM_STATE_LEARN:
            snapshot->state = LOGIC_STATE_LEARN;
            break;
        case LSM_STATE_JOG:
            snapshot->state = LOGIC_STATE_JOG;
            break;
        case LSM_STATE_MEMORY:
            snapshot->state = LOGIC_STATE_MEMORY;
            break;
        default:
            break;
        }
    }
}

/**
 * @brief  取走当前控制模式的云端命令执行结果
 */
u8 Logic_TakeCloudResult(void)
{
    if (g_control_mode == CONTROL_ENCODER)
        return SM_TakeCloudResult();

    return LSM_TakeCloudResult();
}

/**
 * @brief  判断当前是否处于 Work 状态
 *
 * @return 1=Work，0=其他状态

 */
u8 Logic_IsWork(void)
{
    if (EmergencyStop_IsLatched() || g_emergency_stopped)
        return 0;

    if (g_control_mode == CONTROL_ENCODER)
        return (SM_GetState() == STATE_WORK);


    return (LSM_GetState() == LSM_STATE_WORK);
}

/**
 * @brief  判断当前是否处于 Running 状态
 *
 * @return 1=Running，0=其他状态
 */
u8 Logic_IsRunning(void)
{
    if (EmergencyStop_IsLatched() || g_emergency_stopped)
        return 0;

    if (g_control_mode == CONTROL_ENCODER)
        return (SM_GetState() == STATE_RUNNING);


    return (LSM_GetState() == LSM_STATE_RUNNING);
}

/**
 * @brief 判断当前是否可启动或切换到指定方向
 */
u8 Logic_CanStartDirection(u8 dir)
{
    u8 mode;

    if (EmergencyStop_IsLatched() || g_emergency_stopped)
        return 0;
    if (Logic_IsWork())
        return 1;
    if (!Logic_IsRunning())
        return 0;

    mode = (g_control_mode == CONTROL_ENCODER) ?
           Running_GetMode() : LRunning_GetMode();
    return (mode != dir) ? 1 : 0;
}

#include "Logic.h"
#include "LimitOutput.h"

static u16 g_pos_tick;
static u16 g_anim_tick;
static u16 g_statemachine_tick;

/**
 * @brief App 初始化函数指针类型
 */
typedef void (*AppInit)(void);

/**
 * @brief App 运行函数指针类型
 */
typedef void (*AppRun)(void);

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
    LimitOutput_Init();
    g_app_init[g_control_mode]();
}

/**
 * @brief 运行当前控制模式对应的 App 逻辑
 */
void Logic_Run(void)
{
    g_app_run[g_control_mode]();
}

/**
 * @brief  判断当前是否处于 Work 状态
 *
 * @return 1=Work，0=其他状态
 */
u8 Logic_IsWork(void)
{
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
    if (g_control_mode == CONTROL_ENCODER)
        return (SM_GetState() == STATE_RUNNING);

    return (LSM_GetState() == LSM_STATE_RUNNING);
}
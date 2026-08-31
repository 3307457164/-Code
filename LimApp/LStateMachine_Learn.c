#include "LStateMachine_Learn.h"
#include "LStateMachine_Setup.h"
#include "StateMachine_Learn.h"

extern u8 g_learn_external;

/**
 * @brief 进入遥控配对
 */
void LLearn_Entry(void)
{
    g_learn_external = 1;
    Learn_Init();
}

/**
 * @brief 遥控配对心跳
 */
void LLearn_Tick(void)
{
    Learn_AnimTick();
}

/**
 * @brief 上键
 */
LSM_State_t LLearn_OnKeyUp(void)
{
    Learn_OnKeyUp();
    return LSM_STATE_LEARN;
}

/**
 * @brief 下键
 */
LSM_State_t LLearn_OnKeyDown(void)
{
    Learn_OnKeyDown();
    return LSM_STATE_LEARN;
}

/**
 * @brief 确认键
 */
LSM_State_t LLearn_OnConfirm(void)
{
    Learn_OnConfirm();
    return LSM_STATE_LEARN;
}

/**
 * @brief 长按确认：配对列表删除
 */
LSM_State_t LLearn_OnConfirmLong(void)
{
    Learn_OnConfirmLong();
    return LSM_STATE_LEARN;
}

/**
 * @brief 返回键：退出 Learn 回 Setup，内部子菜单则留在 Learn
 */
LSM_State_t LLearn_OnBack(void)
{
    AppState_t st = Learn_OnBack();

    if (st != STATE_LEARN)
    {
        g_learn_external = 0;
        LSetup_KeepIndex();
        return LSM_STATE_SETUP;
    }
    return LSM_STATE_LEARN;
}

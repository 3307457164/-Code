#ifndef __LSTATE_MACHINE_RUNNING_H
#define __LSTATE_MACHINE_RUNNING_H

#include "LStateMachine.h"

#define LSM_RUN_OPEN   1   /* 开门 */
#define LSM_RUN_CLOSE  2   /* 关门 */

#define LSM_STATUS_UP_LIMIT     0x0010   /* bit4 上限位 */
#define LSM_STATUS_DN_LIMIT     0x0020   /* bit5 下限位 */
#define LSM_STATUS_SENSOR_LOST  0x0040   /* bit6 传感器丢失 */

/* 实测：1 表示限位触发，0 表示未触发 */
#define LSM_UP_LIMIT_ACTIVE(st)    (((st) & LSM_STATUS_UP_LIMIT) != 0)
#define LSM_DN_LIMIT_ACTIVE(st)    (((st) & LSM_STATUS_DN_LIMIT) != 0)
#define LSM_SENSOR_LOST_ACTIVE(st) (((st) & LSM_STATUS_SENSOR_LOST) != 0)

void LRunning_Entry(void);
void LRunning_Tick(void);

LSM_State_t LRunning_StartOpen(void);
LSM_State_t LRunning_StartClose(void);
LSM_State_t LRunning_ResumeOpen(void);
LSM_State_t LRunning_ResumeClose(void);
LSM_State_t LRunning_OnReturn(void);
LSM_State_t LRunning_OnComplete(void);
/**
 * @brief  云端停止：频率停机并返回 Work
 */
LSM_State_t LRunning_OnCloudStop(void);

/**
 * @brief  获取当前运行方向
 * @return LSM_RUN_OPEN/LSM_RUN_CLOSE，0=已停止
 */
u8 LRunning_GetMode(void);

/* 机械限位模式估算位置：0=下限位，1000=上限位 */
void LRunning_PositionReset(void);
void LRunning_PositionTick(void);
void LRunning_PositionStart(u8 dir, u8 speed);
void LRunning_PositionSetSpeed(u8 speed);
void LRunning_PositionStop(void);
void LRunning_ObserveLimits(u8 dir, u8 upper, u8 lower);
u8   LRunning_PositionValid(void);
u16  LRunning_PositionGet(void);
u8   LRunning_GetSpeedHz(void);

#endif

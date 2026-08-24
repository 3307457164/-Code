/**
 * @file    Param.h
 * @brief   电机参数保存（EEPROM 扇区 1） - 上下限位角度
 */
#ifndef __PARAM_H
#define __PARAM_H

#include "Type_def.h"
#include "Debug.h"

/* 首启/校验失败默认值（按实际行程改，首次保存后覆盖） */
#define DEFAULT_LIM_UP   90.0f
#define DEFAULT_LIM_DN    0.0f
#define DEFAULT_SLOW_SPD  10     /* 上/下缓行速度默认 (Hz) */
#define DEFAULT_SLOW_DIST 10     /* 上/下缓行距离默认 (cm) */
#define DEFAULT_RUN_SPD   50     /* 整体运行速度默认 (Hz) */
#define DEFAULT_DOOR_HEIGHT_CM  300   /* 门高默认值 (cm) */

extern float g_lim_up;    /* 上限位角度（连续角 0~360） */
extern float g_lim_dn;    /* 下限位角度 */
extern u8 g_slow_up_spd;  /* 上缓行速度 (Hz) */
extern u8 g_slow_dn_spd;  /* 下缓行速度 (Hz) */
extern u8 g_slow_up_dist; /* 上缓行距离 (cm) */
extern u8 g_slow_dn_dist; /* 下缓行距离 (cm) */
extern u8 g_run_spd;      /* 整体运行速度 (Hz) */
extern u16 g_door_height_cm;   /* 门高 (cm) */


void Param_Load(void);    /* 上电调用：读 EEPROM，校验失败用默认值 */
void Param_Save(void);    /* 保存到 EEPROM（擦扇区+写） */

#endif
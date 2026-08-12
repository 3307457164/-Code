/**
 * @file    Param.h
 * @brief   电机参数保存（EEPROM 扇区 1） - 上下限位角度
 */
#ifndef __PARAM_H
#define __PARAM_H

#include "Type_def.h"

/* 首启/校验失败默认值（按实际行程改，首次保存后覆盖） */
#define DEFAULT_LIM_UP   90.0f
#define DEFAULT_LIM_DN    0.0f

extern float g_lim_up;    /* 上限位角度（连续角 0~360） */
extern float g_lim_dn;    /* 下限位角度 */

void Param_Load(void);    /* 上电调用：读 EEPROM，校验失败用默认值 */
void Param_Save(void);    /* 保存到 EEPROM（擦扇区+写） */

#endif
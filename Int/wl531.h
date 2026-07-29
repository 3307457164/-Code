/**
 * @file    Wl531.h
 * @brief   WL531 无线解码模块 - 头文件
 */

#ifndef __WL531_H
#define __WL531_H

#include "Type_def.h"
#include "Config.h"
#include "STC8G_H_GPIO.h"
#include "STC8G_H_Exti.h"
#include "STC8G_H_NVIC.h"
#include "STC8G_H_Timer.h"

/* ---- 引脚定义 ---- */
#define WL531_INT_PORT      GPIO_P3
#define WL531_INT_PIN        GPIO_Pin_2
#define WL531_LEVEL_PORT     GPIO_P3
#define WL531_LEVEL_PIN      GPIO_Pin_3

/* ---- 解码参数（1T / 24MHz） ---- */
/** @brief 同步头最小脉宽（us） */
#define WL531_SYNC_MIN_US    4000
/** @brief 同步头最大脉宽（us） */
#define WL531_SYNC_MAX_US    12000
/** @brief 位0脉宽阈值（us） */
#define WL531_BIT_THRESH_US  1200
/** @brief 接收超时（us） */
#define WL531_TIMEOUT_US     20000
/** @brief 解码数据位数 */
#define WL531_CODE_BITS      24

/* ---- 解码状态 ---- */
typedef enum {
    WL531_STATE_IDLE    = 0,
    WL531_STATE_SYNC    = 1,
    WL531_STATE_DATA    = 2,
    WL531_STATE_DONE    = 3,
} Wl531_State;

/** @brief 解码结果 */
typedef struct {
    u32 value;
    u8  valid;
} Wl531_Result;

/* ---- 公开接口 ---- */

void Wl531_Init(void);
Wl531_Result Wl531_GetCode(void);
void Wl531_Timer_50us(void);

#endif
/**
 * @file    key.h
 * @brief   四按键驱动 - 头文件
 */

#ifndef __KEY_H
#define __KEY_H

#include "Type_def.h"
#include "Config.h"
#include "STC8G_H_GPIO.h"

/* ═══════ 引脚定义 ═══════ */
#define KEY_PORT       P2 //GPIO_P2
#define KEY_UP_PIN     GPIO_Pin_7    /* P2.7 */
#define KEY_DOWN_PIN   GPIO_Pin_6    /* P2.6 */
#define KEY_STOP_PIN   GPIO_Pin_5    /* P2.5 */
#define KEY_LOCK_PIN   GPIO_Pin_4    /* P2.4 */
#define KEY_ALL_MASK   (KEY_UP_PIN | KEY_DOWN_PIN | KEY_STOP_PIN | KEY_LOCK_PIN)

/* ═══════ 消抖参数（10ms 为单位） ═══════ */
#define KEY_DEBOUNCE_TICK  3
#define KEY_LONG_30S       200 //3000
#define KEY_DOUBLE_15S     200

/* ═══════ 按键事件 ═══════ */
typedef enum {
    KEY_NONE          = 0,
    KEY_UP_SHORT      = 1,
    KEY_DOWN_SHORT    = 2,
    KEY_STOP_SHORT    = 3,
    KEY_LOCK_SHORT    = 4,
    KEY_LOCK_LONG     = 5,
    KEY_UP_STOP_LONG  = 6,
    KEY_DN_STOP_LONG  = 7,
} KeyEvent;

/**
 * @brief 按键初始化（配置 GPIO 为高阻 + 内部上拉）
 */
void Key_Init(void);

/**
 * @brief 每 10ms 调用一次，放在定时器 ISR 中
 */
void Key_Scan_10ms(void);

/**
 * @brief 主循环取走一个按键事件
 * @return 按键事件枚举值，取后自动清零
 */
u8 Key_GetEvent(void);

/**
 * @brief 清空所有按键状态（模式切换时调用）
 */
void Key_ClearAll(void);

#endif
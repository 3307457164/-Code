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
#define KEY_RETURN_PIN   GPIO_Pin_5    /* P2.5 */
#define KEY_CONFIRM_PIN   GPIO_Pin_4    /* P2.4 */
#define KEY_ALL_MASK   (KEY_UP_PIN | KEY_DOWN_PIN | KEY_RETURN_PIN | KEY_CONFIRM_PIN)

/* ═══════ 消抖参数（10ms 为单位） ═══════ */
#define KEY_DEBOUNCE_TICK  3
#define KEY_LONG_TIME       200 //3000
#define KEY_DOUBLE_15S     200
#define KEY_REPEAT_START_TICK  38   /* 380ms 后开始重复 */
#define KEY_RELEASE_LOCK_TICK 10    /* 松开后 100ms 内忽略新按下沿 */
#define KEY_REPEAT_INTERVAL    8    /* 每 80ms 重复一次 */

/* ═══════ 按键事件 ═══════ */
typedef enum {
    KEY_NONE          = 0,
    KEY_UP_SHORT      = 1,
    KEY_DOWN_SHORT    = 2,
    KEY_RETURN_SHORT  = 3,
    KEY_CONFIRM_SHORT = 4,
    KEY_CONFIRM_LONG  = 5,
    KEY_UP_RETURN_LONG  = 6,
    KEY_DN_RETURN_LONG  = 7,
    KEY_UP_PRESS      = 8,      /* 按下沿 */
    KEY_DOWN_PRESS    = 9,
    KEY_RETURN_PRESS  = 10,
    KEY_CONFIRM_PRESS = 11,
    KEY_UP_RELEASE    = 12,     /* 松开沿 */
    KEY_DOWN_RELEASE  = 13,
    KEY_RETURN_RELEASE= 14,
    KEY_CONFIRM_RELEASE=15,
    KEY_UP_LONG        = 16,     /* 上键长按/按住重复 */
    KEY_DOWN_LONG      = 17,     /* 下键长按/按住重复 */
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
 * @return 按键事件枚举值，无事件返回 KEY_NONE
 */
u8 Key_GetEvent(void);

/**
 * @brief 清空所有按键状态（模式切换时调用）
 */
void Key_ClearAll(void);

/**
 * @brief 外部输入源注入按键事件（遥控器用），与物理按键进同一队列
 */
void Key_PushRemote(u8 ev);


#endif
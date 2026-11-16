#ifndef __STATE_MACHINE_H
#define __STATE_MACHINE_H

#include "Type_def.h"
#include "Queue.h"
#include "Motor.h"
#define CLOUD_RESULT_NONE    0
#define CLOUD_RESULT_OK      1
#define CLOUD_RESULT_REJECT  2

/* ── 状态枚举 ── */
typedef enum {
    STATE_WORK    = 0,
    STATE_RUNNING = 1,
    STATE_SETUP   = 2,
    STATE_LEARN   = 3,
} AppState_t;

/* ── 事件枚举 ── */
typedef enum {
    EVENT_NONE         = 0,
    EVENT_UP,
    EVENT_DOWN,
    EVENT_BACK,
    EVENT_CONFIRM,
    EVENT_CONFIRM_LONG,
    EVENT_UP_PRESS,
    EVENT_DOWN_PRESS,
    EVENT_UP_RELEASE,
    EVENT_DOWN_RELEASE,
    EVENT_UP_LONG,
    EVENT_DOWN_LONG,
    EVENT_PASSWORD_OK,
    EVENT_RUN_COMPLETE,
    EVENT_CAMERA_OBSTACLE,
    EVENT_CLOUD_OPEN,
    EVENT_CLOUD_CLOSE,
    EVENT_CLOUD_STOP,
} AppEvent_t;

/* ── 转换表条目 ── */
typedef struct {
    AppState_t   cur_state;
    AppEvent_t   event;
    AppState_t (*action)(void);    /* 返回新状态 */
} TransItem_t;

/* ── 状态进入函数类型 ── */
typedef void (*StateEntry_t)(void);

extern Queue_t event_queue;
extern u8 g_lang_cn;   /* 语言标志：1=中文 0=英文（Setup 里切换，各界面共用） */

/* ── 引擎 ── */
void SM_Init(void);
void SM_Run(void);
AppState_t SM_GetState(void);   /* 读当前状态（供刷新函数判断用） */
void SM_Refresh_100ms(void);    /* 100ms 心跳：发起异步位置/速度读 */
void SM_Poll(void);             /* 主循环每圈调用：推进异步读并刷界面 */
void SM_UpdateEncoderLimitOutput(float raw); /* 按当前角度更新限位到位输出 */
void SM_QueueInit(void);
u8 SM_TakeCloudResult(void);
u8 SM_GetLastPosition(float *pos);

#endif
/**
 * @file    debug.h
 * @brief   调试串口 - 头文件
 */

#ifndef __DEBUG_H
#define __DEBUG_H

#include "Config.h"
#include "STC8G_H_UART.h"
#include "STC8G_H_NVIC.h"
#include "STC8G_H_Delay.h"

/* APP log master switch: 1=keep all APP_LOG output, 0=remove at compile time */
#ifndef APP_LOG_ENABLE 
#define APP_LOG_ENABLE 0
#endif

/* Lightweight source tracing: prints trigger source and motor start/stop. */
#ifndef TRACE_ENABLE
#define TRACE_ENABLE 1
#endif

#if APP_LOG_ENABLE
#define APP_LOG(x) x
#else
#define APP_LOG(x)
#endif

#if TRACE_ENABLE
#define TRACE_LOG(x) x
#else
#define TRACE_LOG(x)
#endif


/**
 * @brief 初始化调试串口（UART1, P30/P31, 115200, 8N1）
 */
void Debug_Init(void);

/**
 * @brief 发送字符串 + 自动换行
 * @param str 待发送字符串（以 '\0' 结尾）
 */
void debug_println(const char *str);

/**
 * @brief 发送两个标记字符并换行
 */
void debug_trace2(u8 a, u8 b);

#endif

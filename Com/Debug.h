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

/* APP 日志总开关：1=保留全部 APP_LOG 输出，0=编译时删除 */
#ifndef APP_LOG_ENABLE 
#define APP_LOG_ENABLE 0
#endif

/* 轻量级来源跟踪：输出触发来源和电机启停标记 */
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

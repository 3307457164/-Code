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

/**
 * @brief 初始化调试串口（UART1, P30/P31, 115200, 8N1）
 */
void Debug_Init(void);

/**
 * @brief 发送字符串 + 自动换行
 * @param str 待发送字符串（以 '\0' 结尾）
 */
void debug_println(const char *str);

#endif
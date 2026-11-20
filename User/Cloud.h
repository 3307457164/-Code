/**
 * @file    Cloud.h
 * @brief   云端命令分发与状态上报接口。
 *
 * 本模块负责解析 FS_DTU 已接收的 ASCII 命令，处理运行控制、状态查询、
 * 遥测查询和参数读写，并发送 ACK 及对应状态帧。
 */

#ifndef __CLOUD_H
#define __CLOUD_H

#include "Type_def.h"

/**
 * @brief  初始化云端命令与状态上报模块。
 */
void Cloud_Init(void);

/**
 * @brief  云端任务，必须在主循环中持续调用。
 *
 * @note   本函数负责处理运行命令结果、遥测和参数读写以及状态上报。
 */
void Cloud_Task(void);

#endif

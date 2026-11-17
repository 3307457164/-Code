/**
 * @file    Cloud.h
 * @brief   云端命令分发与状态上报接口。
 *
 * 本模块负责解析 FS_DTU 已接收的 ASCII 命令，将命令交给应用层执行，
 * 并根据应用层执行结果发送 ACK 和状态帧。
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
 * @note   本函数负责处理待执行命令结果、接收新命令并发送状态上报。
 */
void Cloud_Task(void);

#endif

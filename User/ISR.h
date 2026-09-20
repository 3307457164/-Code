/**
 * @file    ISR.h
 * @brief   中断服务函数集中管理 - 头文件
 */

#ifndef __ISR_H
#define __ISR_H

#include "Config.h"
#include "Key.h"
#include "wl531.h"
#include "STC8G_H_UART.h"
#include "SysTick.h"    
#include "FS_DTU.h"

void ISR_Init(void);

#endif
#ifndef __MOTOR_H
#define __MOTOR_H

#include "Config.h"
#include "STC8G_H_UART.h"

/* ---- 设备地址（默认 0x62）---- */
/* #define VFD_ADDR_READ    0xC4
#define VFD_ADDR_WRITE   0xC5 */
#define VFD_DEV_ADDR     0x62
#define VFD_ADDR_READ    ((VFD_DEV_ADDR << 1) | 0)
#define VFD_ADDR_WRITE   ((VFD_DEV_ADDR << 1) | 1)

/* ---- 寄存器地址 ---- */
#define REG_RUN_STATUS        0x00    /* 运行状态 (16-bit, 只读) */
#define REG_OPERATION_MODE    0x02    /* 命令模式 (8-bit, 读写) */
#define REG_CUR_SPEED         0x1C    /* 读当前速度+位置 (连续 8 字节) */
#define REG_TARGET_SPEED      0x2C    /* 写目标速度+位置 (连续 8 字节) */
#define REG_TARGET_POSITION   0x30    /* 目标位置模式(float32) */

/* ---- 运行模式 ---- */
#define MODE_STOP         0
#define MODE_POSITION     5

/* ---- 响应超时 (ms) ---- */
#define MOTOR_RESP_TIMEOUT  100

/* ---- 公开接口 ---- */
void Motor_Init(void);
void Motor_Stop(void);
u8 Motor_RunToPos(float speed_hz, float pos_deg);
float Motor_GetSpeed(void);
float Motor_GetPosition(void);
u8 Motor_WriteReg(u8 reg, u8 len, u8 *dat);
u8 Motor_ReadReg(u8 reg, u8 len, u8 *dat);

void Motor_ScanTest(void);
void Motor_ScanAddr(void);

void Motor_TestRaw(void);
#endif
#ifndef __MOTOR_H
#define __MOTOR_H

#include "Config.h"
#include "STC8G_H_UART.h"

/* ---- 设备地址（默认 0x62）---- */
#define VFD_ADDR_READ    0xC4
#define VFD_ADDR_WRITE   0xC5

/* ---- 常用寄存器地址 ---- */
#define REG_RUN_STATUS         0x00
#define REG_OPERATION_MODE     0x02
#define REG_CUR_SPEED          0x1C
#define REG_CUR_POSITION       0x20
#define REG_TARGET_SPEED       0x2C
#define REG_TARGET_POSITION    0x30

/* ---- 运行模式 ---- */
#define MODE_STOP         0
#define MODE_POSITION     5

/* ---- 响应超时 (ms) ---- */
#define MOTOR_RESP_TIMEOUT  100

/* ---- 公开接口 ---- */
void Motor_Init(void);
void Motor_Stop(void);
void Motor_RunToPos(float speed_hz, float pos_deg);
float Motor_GetSpeed(void);
float Motor_GetPosition(void);
u8 Motor_WriteReg(u8 reg, u8 len, u8 *dat);
u8 Motor_ReadReg(u8 reg, u8 len, u8 *dat);

#endif
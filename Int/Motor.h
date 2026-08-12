/**
 * @file    Motor.h
 * @brief   卷闸门电机(VFD)驱动 - 接口定义
 * @note    寄存器地址以实测可驱动电机的外包固件为准，勿用通用版文档(0x2C/0x30)
 */
#ifndef __MOTOR_H
#define __MOTOR_H

#include "Config.h"
#include "STC8G_H_UART.h"

/* ---- 设备地址（默认 0x62）---- */
#define VFD_DEV_ADDR     0x62
#define VFD_ADDR_READ    ((VFD_DEV_ADDR << 1) | 0)   /* 0xC4 */
#define VFD_ADDR_WRITE   ((VFD_DEV_ADDR << 1) | 1)   /* 0xC5 */

/* ---- 寄存器地址（本 VFD 卷帘门版实测有效）---- */
//#define REG_RUN_STATUS      0x00    /* 运行状态 (16-bit, 只读)，bit4=上限位 bit5=下限位 bit6=传感器丢失 */
//#define REG_CUR_SPEED       0x1C    /* 当前速度+位置 (连续 8 字节, 只读) */

#define REG_OPERATION_MODE  0x02    /* 控制模式 (8-bit, 读写)：0=停机 7=手动V/F */
#define REG_SPEED_CMD       0x04    /* 速度指令 (float32, 写) */
#define REG_TARGET          0x0C    /* 目标速度+位置 (连续 8 字节, 写) */
#define REG_CUR_POSITION    0x20    /* 当前位置 (float32, 度) */
/* 注：通用版协议 0x2C(目标速度+位置)/0x30(目标位置) 在本 VFD 上写无效，
 *     保留仅为参考，勿用于运行控制 */
#define VFD_BLOCK_SPEED_OFF  4      /* 速度 float32（实测在块内偏移 4，点动 10Hz 读回 -10.0） */
#define VFD_BLOCK_POS_OFF   16      /* 位置 float32（实测可用） */

/* ---- 运行模式 ---- */
#define MODE_STOP         0        /* 停机 */
#define MODE_VF_MANUAL    7        /* 手动V/F模式（VFD 默认值，外包固件实测可驱动） */

/* ---- 点动方向 ---- */
#define MOTOR_JOG_STOP    0        /* 停 */
#define MOTOR_JOG_UP      1        /* 正转 */
#define MOTOR_JOG_DN      2        /* 反转 */

/* ---- 响应超时 (ms) ---- */
#define MOTOR_RESP_TIMEOUT  50
#define MOTOR_ASYNC_DRAIN_MS 15   /* 异步读排空：距最后一次写帧发完 >=15ms 才发读帧（不够可调20） */
#define MOTOR_ASYNC_RESP_TIMEOUT 1000 /* 异步读应答超时：放宽到 1s，迟到应答不再被丢/混入下一轮（阻塞读仍用 50ms） */
#define MOTOR_ASYNC_IDLE_MS 40   /* 异步读字节间空闲超时：收到首字节后 40ms 无新字节=半截/垃圾帧，快速放弃；也用作发帧前线路安静判定 */

/* ---- 公开接口 ---- */
void  Motor_Init(void);                              /* 初始化 UART2 (P1.0/P1.1, 9600) */
u8    Motor_WriteReg(u8 reg, u8 len, u8 *dat);       /* 写寄存器（发完即成功，不回包等待） */
u8    Motor_ReadReg(u8 reg, u8 len, u8 *dat);        /* 读寄存器（含 CRC 校验） */
void  Motor_SetMode(u8 mode);                        /* 设置控制模式 */
void  Motor_Stop(void);                              /* 停机（无延时版） */
void  Motor_Jog(u8 dir);                             /* 点动：持续转/停（阻塞版，仅参考） */
void  Motor_JogStart(u8 dir);                        /* 非阻塞点动：按下/松开只记方向 */
void  Motor_JogPoll(void);                           /* 主循环每圈调用：推进点动命令序列 */
u8    Motor_RunToPos(float speed_hz, float pos_deg); /* 以指定速度运行到目标位置 */
u8    Motor_GetPosition(float *pos);                 /* 读当前位置 (度) */
u8 Motor_GetPosSpeed(float *pos, float *spd);
u8    Motor_AsyncRead(u8 reg, u8 len);                 /* 启动异步读（非阻塞） */
u8    Motor_AsyncPoll(u8 *dat);                        /* 每圈轮询，完成返回 1 */
u8    Motor_AsyncReadPosSpeed(void);                   /* 启动异步读位置+速度块 */
u8    Motor_AsyncBusy(void);                     /* 1=异步读进行中，0=空闲/已被写命令取消 */
u8    Motor_AsyncPollPosSpeed(float *pos, float *spd); /* 轮询并解析位置+速度 */
#endif

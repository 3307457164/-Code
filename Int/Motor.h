/**
 * @file    Motor.h
 * @brief   卷闸门电机(VFD)驱动 - 接口定义
 */

#ifndef __MOTOR_H
#define __MOTOR_H

#include "Config.h"
#include "STC8G_H_UART.h"

/* ---- 设备地址 ---- */
#define VFD_DEV_ADDR      0x62
#define VFD_ADDR_READ     ((VFD_DEV_ADDR << 1) | 0)   /* 0xC4 */
#define VFD_ADDR_WRITE    ((VFD_DEV_ADDR << 1) | 1)   /* 0xC5 */

/* ---- 寄存器地址 ---- */
#define REG_RUN_STATUS       0x00    /* 运行状态：bit4=上限位 bit5=下限位 bit6=传感器丢失 */
#define REG_DEVICE_ADDR      0x54    /* 设备地址 (8-bit, 读写) */
#define REG_OPERATION_MODE   0x02
#define REG_TARGET_SPEED     0x0C
#define REG_TARGET_POSITION  0x10
#define REG_TELEM_START      0x14
#define REG_TELEM_LEN        16
#define REG_TELEM_TEMP       0x34
#define REG_TELEM_TEMP_LEN   2
#define REG_CUR_POSITION     0x30

/* ----限位开关开关状态在寄存器中的位---- */
#define RUN_STATUS_UP_LIMIT     0x0010   /* bit4 */
#define RUN_STATUS_DN_LIMIT     0x0020   /* bit5 */
#define RUN_STATUS_SENSOR_LOST  0x0040   /* bit6 */

/* ---- 控制模式 ---- */
#define MODE_FREQ      1 //频率模式
#define MODE_POSITION  7 //位置模式

/**
 * @brief 变频器诊断数据快照
 */
typedef struct
{
    float output_power;   /* 输出功率，单位 W */
    float iq;             /* 转矩电流，单位 A */
    float vbus;           /* 直流母线电压，单位 V */
    float ntc_temp;       /* NTC 温度，单位 °C */
} Motor_Telemetry_t;

/* ---- 响应超时 (ms) ---- */
#define MOTOR_RESP_TIMEOUT       50
#define MOTOR_ASYNC_DRAIN_MS     15
#define MOTOR_ASYNC_RESP_TIMEOUT 1000
#define MOTOR_STATUS_RESP_TIMEOUT 80
#define MOTOR_ASYNC_IDLE_MS      40

/* ---- 接口 ---- */
void Motor_Init(void);
void Motor_Stop(void);
void Motor_StopAt(float target_deg);
u8   Motor_GetDeviceAddr(u8 *addr);   /* 上电读设备地址，1=成功 */
u8   Motor_RunToPos(float speed_hz, float pos_deg);//电机位置模式:按照指定速度运行到指定位置
u8   Motor_GetPosition(float *pos);//获取角度:阻塞
float Motor_GetVfdTargetPos(void);/*读VFD内部目标角度(0x10)，失败返回-1*/
u8   Motor_AsyncReadPos(void);//启动读角度(异步不阻塞循环)
u8   Motor_AsyncBusy(void);//检查是否正在异步读
u8   Motor_AsyncPollPos(float *pos);//主循环调用,异步读实现函数
u8   Motor_AsyncReadStatus(void);//启动异步读限位状态
u8   Motor_AsyncPollStatus(u16 *status);//主循环调用,完成异步限位读取
u8   Motor_AsyncReadTelemetry(void);//启动异步读诊断数据
u8   Motor_AsyncPollTelemetry(Motor_Telemetry_t *telem);//完成异步诊断读取
void Motor_FreqJogStart(float freq_hz);//按键点动：非阻塞启动频率输出
void Motor_FreqJogCancel(void);//取消尚未完成的频率点动命令
void Motor_FreqJogPoll(void);//主循环推进频率点动命令
void Motor_UpdateTarget(float speed_hz, float pos_deg);   /* 中途更新速度+目标 */
void Motor_RunFreq(float freq_hz);/*频率模式运行函数*/
void Motor_StopFreq(void);/*频率模式停止函数*/
u8   Motor_GetRunStatus(u16 *status);/*获取限位开关状态，对应位为1表示限位触发*/
void Motor_EmergencyStop(void);

#endif

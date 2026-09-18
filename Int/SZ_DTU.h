/**
 * @file    SZ_DTU.h
 * @brief   顺舟透传 DTU 通信接口
 *
 * UART4：P0.2=RX4，P0.3=TX4，115200 8N1
 *
 * 协议格式：
 * $<类型>,<序号>,<命令>,<参数>,<CRC8>\r\n
 *
 * MCU 当前只接收云端下发的 C 命令：
 * $C,00001,OPEN,0,CRC
 *
 * MCU 发送：
 * $A,00001,OK,0,CRC
 * $S,00002,DOOR=OPEN,POS=100,CRC
 * $H,00003,PING,0,CRC
 */
#ifndef __SZ_DTU_H
#define __SZ_DTU_H

#include "Type_def.h"

/* 接口返回值 */
#define SZ_DTU_OK      1
#define SZ_DTU_FAIL    0

/* 命令和参数的最大长度，包含字符串结束符 */
#define SZ_DTU_CMD_MAX 12
#define SZ_DTU_ARG_MAX 24

/**
 * @brief 一条云端下发命令
 */
typedef struct
{
    u16  seq;                       /* 命令序号：1 到 99999 */
    char cmd[SZ_DTU_CMD_MAX];       /* OPEN / CLOSE / STOP / GET_STATUS */
    char arg[SZ_DTU_ARG_MAX];       /* 命令参数，没有参数时为 "0" */
} SZ_DTU_Event_t;

/**
 * @brief 初始化顺舟 DTU 通信
 * @note  必须在 EA=1 之前调用
 */
void SZ_DTU_Init(void);

/**
 * @brief 顺舟 DTU 周期任务
 * @note  放在主循环里，每次循环调用一次
 */
void SZ_DTU_Task(void);

/**
 * @brief 取一条云端下发命令
 * @param evt 输出命令结构体
 * @return SZ_DTU_OK 表示取到命令，SZ_DTU_FAIL 表示当前没有命令
 */
u8 SZ_DTU_GetEvent(SZ_DTU_Event_t *evt);

/**
 * @brief 回复命令 ACK
 * @param seq    对应命令的序号
 * @param result 命令结果，例如 "OK"、"BUSY"、"REJECT"
 */
u8 SZ_DTU_SendAck(u16 seq, const char *result);

/**
 * @brief 上报状态
 * @param status 状态名称，例如 "DOOR=OPEN"
 * @param arg    附加参数，例如 "POS=100"
 */
u8 SZ_DTU_SendStatus(const char *status, const char *arg);

#endif
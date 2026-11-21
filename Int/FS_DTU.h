/**
 * @file    FS_DTU.h
 * @brief   飞思创 MQTT 透传 ASCII 协议接口
 *
 * MQTT 主题：
 *   模块订阅：door/${IMEI}/cmd
 *   模块发布：door/${IMEI}/state
 *
 * 当前使用的帧类型：
 *   C：云端下发命令
 *   A：设备回复 ACK
 *   S：设备上报状态、遥测或配置查询结果
 *
 * 帧格式：
 *   $C,<序号>,<命令>,<参数>,<CRC8>\r\n
 *   $A,<序号>,<结果>,<参数>,<CRC8>\r\n
 *   $S,<序号>,<状态>,<参数>,<CRC8>\r\n
 *
 * 说明：
 *   1. 当前产品不发送 $H 应用层心跳；
 *   2. 设备身份由 MQTT 主题中的 IMEI 表示；
 *   3. 序号为 1~99999 的 5 位十进制；
 *   4. CRC8 多项式为 0x07，初值为 0x00。
 */
#ifndef __FS_DTU_H
#define __FS_DTU_H

#include "Type_def.h"

/* 接口执行结果 */
#define FS_DTU_OK       1
#define FS_DTU_FAIL     0

/* 命令和参数包含结束符的最大缓冲区长度 */
#define FS_DTU_CMD_MAX  12
#define FS_DTU_ARG_MAX  24

/**
 * @brief 一条云端下发命令
 */
typedef struct
{
    u16  seq;                       /* 云端命令序号：1~99999 */
    char cmd[FS_DTU_CMD_MAX];       /* 命令字符串 */
    char arg[FS_DTU_ARG_MAX];       /* 参数字符串，无参数时为 "0" */
} FS_DTU_Command_t;

/**
 * @brief  初始化 FS_DTU 通信接口
 *
 * @note   UART4 使用 P0.2=RX4、P0.3=TX4、115200 8N1。
 * @note   必须在全局中断 EA=1 之前调用。
 * @note   本函数只初始化 UART4，不配置飞思创模块的 MQTT 参数。
 */
void FS_DTU_Init(void);

/**
 * @brief  FS_DTU 周期任务
 *
 * @note   必须在主循环中持续调用。
 * @note   本函数负责接收 UART4 数据、解析命令行并处理重复命令。
 */
void FS_DTU_Task(void);

/**
 * @brief  获取一条已解析的云端命令
 *
 * @param  cmd 用于保存命令，不能为空
 *
 * @return FS_DTU_OK 表示取得命令，FS_DTU_FAIL 表示当前没有命令
 *
 * @note   取得命令后，内部待处理命令会被清除。
 * @note   本函数只负责接口层，不把命令映射为应用事件。
 */
u8 FS_DTU_GetCommand(FS_DTU_Command_t *cmd);

/**
 * @brief  回复云端命令 ACK
 *
 * @param  seq    对应命令的序号
 * @param  result 处理结果，例如 "OK"、"BUSY"、"REJECT"
 *
 * @return FS_DTU_OK 表示已写入 UART4，FS_DTU_FAIL 表示发送失败
 *
 * @note   相同序号的重复命令会重发最近一次 ACK。
 */
u8 FS_DTU_SendAck(u16 seq, const char *result);

/**
 * @brief  向云端上报状态、遥测或配置响应
 *
 * @param  status 状态名称，例如 "OPENING"、"TELEM"、"CFG"
 * @param  arg    附加参数，例如 "POS=55.2;SPD=60"、"V=310.2;I=2.3;P=700"
 *
 * @return FS_DTU_OK 表示已写入 UART4，FS_DTU_FAIL 表示发送失败
 */
u8 FS_DTU_SendStatus(const char *status, const char *arg);

/**
 * @brief  发送应用层心跳（兼容保留）
 *
 * @return FS_DTU_OK 表示已发送，FS_DTU_FAIL 表示未发送
 *
 * @note   当前产品不使用应用层心跳，本接口保留用于兼容调试。
 */
u8 FS_DTU_SendHeartbeat(void);

/**
 * @brief  原样发送一段文本
 *
 * @param  text 以 '\0' 结束的文本
 *
 * @return FS_DTU_OK 表示已写入 UART4，FS_DTU_FAIL 表示发送失败
 *
 * @note   本函数不添加 '$'、CRC、CR、LF。
 * @note   仅用于调试或特殊用途，正常协议发送不要使用。
 */
u8 FS_DTU_SendRaw(const char *text);

/**
 * @brief  设置 MQTT 是否已经连接
 *
 * @param  ready 1 表示 MQTT 已连接，0 表示未连接
 *
 * @note   后续模块配置层收到连接成功事件后调用本函数。
 * @note   当前产品未调用本接口，保留用于兼容调试。
 */
void FS_DTU_SetMqttReady(u8 ready);

/**
 * @brief  查询 MQTT 是否已经连接
 *
 * @return 1 表示已连接，0 表示未连接
 */
u8 FS_DTU_IsMqttReady(void);

/**
 * @brief  从 UART4 中断提交一个接收字节
 *
 * @param  dat UART4 收到的数据
 *
 * @note   只能由 User/ISR.c 中的 UART4 中断服务函数调用。
 * @note   本函数只把数据压入接收队列，不解析协议。
 */
void FS_DTU_RxIsrByte(u8 dat);

#endif

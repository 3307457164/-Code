/**
 * @file    RcPair.h
 * @brief   遥控配对表模块 - 头文件
 * @note    每个设备存 4 个键（上/下/停/确认）的完整 24bit 码；
 *          配对表存 EEPROM 扇区 0，电机参数预留扇区 1，互不擦除。
 */

#ifndef __RC_PAIR_H
#define __RC_PAIR_H

#include "Type_def.h"

/* ---- 配对表参数 ---- */
#define RC_PAIR_MAX         5      /* 槽位数 */
#define RC_PAIR_KEY_UP      0      /* 键序号：上 */
#define RC_PAIR_KEY_DN      1      /* 键序号：下 */
#define RC_PAIR_KEY_STOP    2      /* 键序号：停（遥控停止键） */
#define RC_PAIR_KEY_OK      3      /* 键序号：确认 */

/* ---- EEPROM 布局（扇区 0，512B，与参数区分开）----
 * 0x0000: 魔数 2B（0xAA 0x55）
 * 0x0002: 有效设备数 1B
 * 0x0004 + i*14: 槽 i（13B 结构 + 1B 补齐），i=0..4，到 0x0048 结束
 * 0x0049~0x01FF: 扇区 0 内空闲
 * 电机参数在扇区 1（0x0200 起，见 Eeprom.h EEPROM_ADDR_PARAM），互不擦除 */
#define RC_PAIR_MAGIC0      0xAA
#define RC_PAIR_MAGIC1      0x55
#define RC_PAIR_ADDR_MAGIC  0x0000
#define RC_PAIR_ADDR_COUNT  0x0002
#define RC_PAIR_ADDR_SLOT0  0x0004
#define RC_PAIR_SLOT_SIZE   14

/**
 * @brief 上电读一次配对表进 RAM（含魔数校验，无效自动重写）
 */
void RcPair_Load(void);

/**
 * @brief 新增一个设备（4 键完整 24bit 码），立即写 EEPROM
 * @param up     上键码
 * @param dn     下键码
 * @param stop   停键码
 * @param ok     确认键码
 * @return 分配的槽号 0..4；表已满返回 0xFF
 */
u8   RcPair_Add(u32 up, u32 dn, u32 stop, u32 ok);

/**
 * @brief 删除指定槽位的设备，立即写 EEPROM
 * @param idx 槽号 0..4
 */
void RcPair_Remove(u8 idx);

/**
 * @brief 获取当前有效设备数
 * @return 0..5
 */
u8   RcPair_Count(void);

/**
 * @brief 配对表是否已满
 * @return 1=满 0=未满
 */
u8   RcPair_IsFull(void);

/**
 * @brief 用完整 24bit 码查配对表
 * @param code24 遥控解码出的 24bit 码
 * @return 键序号 0..3（上/下/停/确认）；未配对返回 0xFF
 */
u8   RcPair_Match(u32 code24);

/**
 * @brief 取某设备某键的 24bit 码
 * @param dev 槽号 0..4
 * @param key 键序号 0..3
 * @return 24bit 码；槽无效或键序号越界返回 0
 */
u32  RcPair_GetCode(u8 dev, u8 key);

/**
 * @brief 清空全部配对（擦除扇区 0 + 重置 RAM 镜像）
 */
void RcPair_Clear(void);

#endif
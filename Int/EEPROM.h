/**
 * @file    Eeprom.h
 * @brief   内置 EEPROM（IAP 数据区）驱动 - 头文件
 * @note    分区规划：扇区 0 = 遥控配对表（RcPair），扇区 1 = 电机参数预留。
 *          ISP 里"设置用户 EEPROM 大小"需 ≥ 1K（2 扇区）。
 */

#ifndef __EEPROM_H
#define __EEPROM_H

#include "Type_def.h"

/* EEPROM 扇区大小（512B，芯片硬件擦除粒度，与总容量大小无关） */
#define EEPROM_SECTOR_SIZE  512

/* 电机参数区起始地址（扇区 1，0x0200~0x03FF），供后续参数模块使用 */
#define EEPROM_ADDR_PARAM   0x0200

/**
 * @brief 读取 1 字节
 * @param addr EEPROM 地址（0x0000 起）
 * @return 该地址存储的数据
 */
u8  Eeprom_ReadByte(u16 addr);

/**
 * @brief 连续读取 len 字节
 * @param addr 起始地址
 * @param buf  输出缓冲区指针
 * @param len  读取字节数
 */
void Eeprom_Read(u16 addr, u8 *buf, u8 len);

/**
 * @brief 写 1 字节（Flash 只能 1→0，所在扇区必须先擦除）
 * @param addr EEPROM 地址
 * @param dat  要写入的数据
 */
void Eeprom_WriteByte(u16 addr, u8 dat);

/**
 * @brief 连续写入 len 字节（所在扇区必须先擦除）
 * @param addr 起始地址
 * @param buf  源数据指针
 * @param len  写入字节数
 */
void Eeprom_Write(u16 addr, const u8 *buf, u8 len);

/**
 * @brief 擦除 512 字节整扇区
 * @param addr 目标扇区内任意地址即可（内部自动对齐到 512B 边界）
 */
void Eeprom_EraseSector(u16 addr);

/**
 * @brief 软件复位（IAP_CONTR.SWRST），复位后从 main() 重新启动
 */
void Eeprom_SoftReset(void);

#endif
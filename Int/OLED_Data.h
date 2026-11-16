/**
 * @file    OLED_Data.h
 * @brief   OLED 字模与图像数据 - 头文件
 *          GB2312 中文 16x16 字模，ASCII 6x8/8x16 字模
 */

#ifndef __OLED_DATA_H
#define __OLED_DATA_H

#include "Type_def.h"

/* ---- 中文字模结构 ---- */
typedef struct {
    char Index[3];      /* GB2312 汉字索引（2字节 + '\0'） */
    u8   Data[32];      /* 16x16 字模数据 */
} ChineseCell_t;

/* ---- ASCII 字模 ---- */
extern u8 code OLED_F8x16[][16];
extern u8 code OLED_F6x8[][6];

/* ---- 中文字模表（以空 Index 结尾） ---- */
extern ChineseCell_t code OLED_CF16x16[];

extern u8 code LockIcon[];
extern u8 code GearIcon[];
extern u8 code RollerDoorIcon[];
extern u8 code RunIcon[];
extern u8 code StopIcon[];
extern u8 code ArrowUpIcon[];
extern u8 code ArrowDownIcon[];
extern u8 code RemoteIcon[];
extern u8 code SetupArrowUpIcon[];
extern u8 code SetupArrowDnIcon[];
extern u8 code WarningIcon[];
extern u8 code EmergencyStopIcon[];
extern u8 code logoData[];
#endif

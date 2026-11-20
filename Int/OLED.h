/**
 * @file    OLED.h
 * @brief   OLED SH1106 128x64 驱动 - 头文件
 *          硬件 I2C (P1.4/P1.5), 从机地址 0x78
 *          中文 GB2312 16x16 自动识别，ASCII 8x16
 */

#ifndef __OLED_H
#define __OLED_H

#include "Type_def.h"
#include "Config.h"
#include "STC8G_H_GPIO.h"
#include "STC8G_H_I2C.h"
#include "STC8G_H_Switch.h"
#include "OLED_Data.h"
#include "STC8G_H_Delay.h"

/* ---- 字体尺寸 ---- */
#define OLED_8X16       8

/* ---- 填充参数 ---- */
#define OLED_UNFILLED   0
#define OLED_FILLED     1

/* ---- 显存 ---- */
extern u8 OLED_Buf[8][128];

/* ---- 初始化 ---- */
void OLED_Init(void);

/* ---- 更新 ---- */
void OLED_Update(void);
void OLED_UpdateArea(u8 x, u8 y, u8 w, u8 h);

/* ---- 清屏 ---- */
void OLED_Clear(void);
void OLED_ClearArea(u8 x, u8 y, u8 w, u8 h);

/* ---- 反色 ---- */
void OLED_Reverse(void);
void OLED_ReverseArea(u8 x, u8 y, u8 w, u8 h);

/* ---- 文本 ---- */
void OLED_ShowChar(u8 x, u8 y, char ch, u8 size);
void OLED_ShowString(u8 x, u8 y, char *str, u8 size);

/* ---- 数字 ---- */
void OLED_ShowNum(u8 x, u8 y, u32 num, u8 len, u8 size);
void OLED_ShowSignedNum(u8 x, u8 y, int32 num, u8 len, u8 size);
void OLED_ShowHexNum(u8 x, u8 y, u32 num, u8 len, u8 size);
void OLED_ShowFloatNum(u8 x, u8 y, double num, u8 int_len, u8 frac_len, u8 size);
void OLED_ShowSignedFloatNum(u8 x, u8 y, double num, u8 int_len, u8 frac_len, u8 size);

/* ---- 位图 ---- */
void OLED_ShowImage(u8 x, u8 y, u8 w, u8 h, u8 *img);
void OLED_ShowImageFlipY(u8 x, u8 y, u8 w, u8 h, u8 *img);

/* ---- 绘图 ---- */
void OLED_DrawPoint(u8 x, u8 y);
u8   OLED_GetPoint(u8 x, u8 y);
void OLED_DrawLine(u8 x0, u8 y0, u8 x1, u8 y1);
void OLED_DrawRect(u8 x, u8 y, u8 w, u8 h, u8 filled);
void OLED_DrawCircle(u8 x0, u8 y0, u8 r, u8 filled);

#endif

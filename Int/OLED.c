/**
 * @file    OLED.c
 * @brief   OLED SH1106 128x64 驱动 - 实现
 *          硬件 I2C (P1.4/P1.5), 从机地址 0x78
 *          中文 GB2312 16x16 自动识别，ASCII 6x8 / 8x16
 */

#include "OLED.h"

/* ---- 显存 ---- */
u8 OLED_Buf[8][128];

/* ========================== 内部辅助 ========================== */

/**
 * @brief 通过硬件 I2C 写一条命令到 SH1106
 * @param cmd 命令字节
 */
static void OLED_WriteCmd(u8 cmd)
{
    I2C_WriteNbyte(0x78, 0x00, &cmd, 1);
}

/**
 * @brief 通过硬件 I2C 写入连续数据块
 * @param dat 数据起始地址
 * @param len 数据长度（字节）
 */
static void OLED_WriteDataBuf(u8 *dat, u8 len)
{
    I2C_WriteNbyte(0x78, 0x40, dat, len);
}

/**
 * @brief 通过硬件 I2C 写入单个数据字节
 * @param dat 数据字节
 */
static void OLED_WriteData(u8 dat)
{
    I2C_WriteNbyte(0x78, 0x40, &dat, 1);
}

/**
 * @brief 设置 SH1106 的页地址和列地址
 * @param page 页号（0~7）
 * @param col  列号（0~127）
 */
static void OLED_SetPos(u8 page, u8 col)
{
    col += 2;
    OLED_WriteCmd(0xB0 | page);
    OLED_WriteCmd(0x10 | (col >> 4));
    OLED_WriteCmd(0x00 | (col & 0x0F));
}

/**
 * @brief 在字库中查找 GB2312 汉字，返回 16x16 字模指针
 * @param word 两个字节的 GB2312 汉字编码
 * @return 字模数据指针，未找到返回 0
 */
static u8 code *OLED_FindChinese(char *word)
{
    u8 i;

    for (i = 0; ; i++) {
        if (OLED_CF16x16[i].Index[0] == 0) break;
        if (OLED_CF16x16[i].Index[0] == word[0] &&
            OLED_CF16x16[i].Index[1] == word[1]) {
            return (u8 code *)OLED_CF16x16[i].Data;
        }
    }
    return 0;
}

/* ========================== 初始化 ========================== */

/**
 * @brief 初始化 OLED 模块
 *        配置 P1.4/P1.5 为开漏输出并切换到硬件 I2C，
 *        发送 SH1106 初始化命令序列，清空显存并全屏刷新
 */
void OLED_Init(void)
{
    GPIO_InitTypeDef gpio;
    I2C_InitTypeDef  i2c;

    I2C_SW(I2C_P14_P15);

    gpio.Mode = GPIO_OUT_OD;
    gpio.Pin  = GPIO_Pin_4 | GPIO_Pin_5;
    GPIO_Inilize(GPIO_P1, &gpio);

    i2c.I2C_Speed   = 13;//400k
    i2c.I2C_Enable  = ENABLE;
    i2c.I2C_Mode    = I2C_Mode_Master;
    i2c.I2C_MS_WDTA = DISABLE;
    I2C_Init(&i2c);

    OLED_WriteCmd(0xAE);
    OLED_WriteCmd(0xD5);
    OLED_WriteCmd(0x80);
    OLED_WriteCmd(0xA8);
    OLED_WriteCmd(0x3F);
    OLED_WriteCmd(0xD3);
    OLED_WriteCmd(0x00);
    OLED_WriteCmd(0x40);
    OLED_WriteCmd(0xA1);
    OLED_WriteCmd(0xC8);
    OLED_WriteCmd(0xDA);
    OLED_WriteCmd(0x12);
    OLED_WriteCmd(0x81);
    OLED_WriteCmd(0xCF);
    OLED_WriteCmd(0xD9);
    OLED_WriteCmd(0xF1);
    OLED_WriteCmd(0xDB);
    OLED_WriteCmd(0x30);
    OLED_WriteCmd(0xA4);
    OLED_WriteCmd(0xA6);
    OLED_WriteCmd(0x8D);
    OLED_WriteCmd(0x14);
    OLED_WriteCmd(0xAF);

    OLED_Clear();
    OLED_Update();
}

/* ========================== 更新 ========================== */

/**
 * @brief 全屏刷新
 *        将显存数组 OLED_Buf 的全部数据逐页发送到 SH1106
 */
void OLED_Update(void)
{
    u8 page, col;

    for (page = 0; page < 8; page++) {
        OLED_SetPos(page, 0);
        for (col = 0; col < 128; col++) {
            OLED_WriteData(OLED_Buf[page][col]);
        }
    }
}

/**
 * @brief 局部刷新
 *        只更新指定矩形区域的显存数据到屏幕
 * @param x 区域左上角 X 坐标（0~127）
 * @param y 区域左上角 Y 坐标（0~63）
 * @param w 区域宽度（像素）
 * @param h 区域高度（像素）
 */
void OLED_UpdateArea(u8 x, u8 y, u8 w, u8 h)
{
    u8 page_start, page_end, i;

    if (x + w > 128) w = 128 - x;
    if (y + h > 64)  h = 64 - y;

    page_start = y / 8;
    page_end   = (y + h - 1) / 8;

    for (i = page_start; i <= page_end && i < 8; i++) {
        OLED_SetPos(i, x);
        OLED_WriteDataBuf(&OLED_Buf[i][x], w);
    }
}

/* ========================== 清屏 ========================== */

/**
 * @brief 清空显存（全屏变黑）
 */
void OLED_Clear(void)
{
    u8 i, j;
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 128; j++) {
            OLED_Buf[i][j] = 0x00;
        }
    }
}

/**
 * @brief 局部清空显存
 * @param x 区域左上角 X 坐标
 * @param y 区域左上角 Y 坐标
 * @param w 区域宽度（像素）
 * @param h 区域高度（像素）
 */
void OLED_ClearArea(u8 x, u8 y, u8 w, u8 h)
{
    u8 i, j;

    for (j = y; j < y + h && j < 64; j++) {
        for (i = x; i < x + w && i < 128; i++) {
            OLED_Buf[j / 8][i] &= ~(1 << (j & 0x07));
        }
    }
}

/* ========================== 反色 ========================== */

/**
 * @brief 全屏反色
 */
void OLED_Reverse(void)
{
    u8 i, j;
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 128; j++) {
            OLED_Buf[i][j] = ~OLED_Buf[i][j];
        }
    }
}

/**
 * @brief 局部反色
 * @param x 区域左上角 X 坐标
 * @param y 区域左上角 Y 坐标
 * @param w 区域宽度（像素）
 * @param h 区域高度（像素）
 */
void OLED_ReverseArea(u8 x, u8 y, u8 w, u8 h)
{
    u8 i, j;

    for (j = y; j < y + h && j < 64; j++) {
        for (i = x; i < x + w && i < 128; i++) {
            if (OLED_Buf[j / 8][i] & (1 << (j & 0x07)))
                OLED_Buf[j / 8][i] &= ~(1 << (j & 0x07));
            else
                OLED_Buf[j / 8][i] |= (1 << (j & 0x07));
        }
    }
}

/* ========================== 绘图 ========================== */

/**
 * @brief 画点
 * @param x X 坐标（0~127），越界忽略
 * @param y Y 坐标（0~63），越界忽略
 */
void OLED_DrawPoint(u8 x, u8 y)
{
    if (x >= 128 || y >= 64) return;
    OLED_Buf[y / 8][x] |= (1 << (y & 0x07));
}

/**
 * @brief 读点
 * @param x X 坐标（0~127）
 * @param y Y 坐标（0~63）
 * @return 像素值：0 熄灭，1 点亮
 */
u8 OLED_GetPoint(u8 x, u8 y)
{
    if (x >= 128 || y >= 64) return 0;
    return (OLED_Buf[y / 8][x] >> (y & 0x07)) & 0x01;
}

/**
 * @brief 画线（Bresenham 算法）
 * @param x0 起点 X 坐标（0~127）
 * @param y0 起点 Y 坐标（0~63）
 * @param x1 终点 X 坐标（0~127）
 * @param y1 终点 Y 坐标（0~63）
 */
void OLED_DrawLine(u8 x0, u8 y0, u8 x1, u8 y1)
{
    int16 dx, dy, sx, sy, err, e2;
    u8    cx, cy;

    cx = x0;
    cy = y0;

    dx  = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    dy  = (y1 > y0) ? (y1 - y0) : (y0 - y1);
    sx  = (x0 < x1) ? 1 : -1;
    sy  = (y0 < y1) ? 1 : -1;
    err = dx - dy;

    while (1) {
        OLED_DrawPoint(cx, cy);
        if (cx == x1 && cy == y1) break;
        e2 = err * 2;
        if (e2 > -dy) { err -= dy; cx += sx; }
        if (e2 <  dx) { err += dx; cy += sy; }
    }
}

/**
 * @brief 画矩形
 * @param x      左上角 X 坐标（0~127）
 * @param y      左上角 Y 坐标（0~63）
 * @param w      宽度（像素）
 * @param h      高度（像素）
 * @param filled OLED_UNFILLED=仅边框, OLED_FILLED=实心
 */
void OLED_DrawRect(u8 x, u8 y, u8 w, u8 h, u8 filled)
{
    u8 i, j;

    if (filled) {
        for (j = 0; j < h; j++) {
            for (i = 0; i < w; i++) {
                OLED_DrawPoint(x + i, y + j);
            }
        }
    } else {
        for (i = 0; i < w; i++) {
            OLED_DrawPoint(x + i, y);
            OLED_DrawPoint(x + i, y + h - 1);
        }
        for (j = 0; j < h; j++) {
            OLED_DrawPoint(x, y + j);
            OLED_DrawPoint(x + w - 1, y + j);
        }
    }
}

/**
 * @brief 画圆（Bresenham 算法）
 * @param x0     圆心 X 坐标（0~127）
 * @param y0     圆心 Y 坐标（0~63）
 * @param r      半径（像素）
 * @param filled OLED_UNFILLED=仅圆周, OLED_FILLED=实心
 */
void OLED_DrawCircle(u8 x0, u8 y0, u8 r, u8 filled)
{
    int16 x, y, d, j;

    x = 0;
    y = r;
    d = 1 - r;

    while (x <= y) {
        if (filled) {
            for (j = -x; j <= x; j++) {
                OLED_DrawPoint(x0 + j, y0 + y);
                OLED_DrawPoint(x0 + j, y0 - y);
            }
            for (j = -y; j <= y; j++) {
                OLED_DrawPoint(x0 + j, y0 + x);
                OLED_DrawPoint(x0 + j, y0 - x);
            }
        } else {
            OLED_DrawPoint(x0 + x, y0 + y);
            OLED_DrawPoint(x0 + y, y0 + x);
            OLED_DrawPoint(x0 - x, y0 + y);
            OLED_DrawPoint(x0 - y, y0 + x);
            OLED_DrawPoint(x0 + x, y0 - y);
            OLED_DrawPoint(x0 + y, y0 - x);
            OLED_DrawPoint(x0 - x, y0 - y);
            OLED_DrawPoint(x0 - y, y0 - x);
        }
        if (d < 0) {
            d += 2 * x + 1;
        } else {
            d += 2 * (x - y) + 1;
            y--;
        }
        x++;
    }
}

/* ========================== 文本显示 ========================== */

/**
 * @brief 显示单个 ASCII 字符
 * @param x    字符左上角 X 坐标（0~127）
 * @param y    字符左上角 Y 坐标（0~63）
 * @param ch   要显示的 ASCII 字符（0x20~0x7E）
 * @param size 字体：OLED_6X8 或 OLED_8X16
 */
void OLED_ShowChar(u8 x, u8 y, char ch, u8 size)
{
    u8 i, j;
    u8 temp;

    if (size == OLED_6X8) {
        if (ch < ' ' || ch > '~') ch = ' ';
        OLED_ClearArea(x, y, 6, 8);   /* 先清格再画，防旧字残留重叠 */
        for (i = 0; i < 6; i++) {
            temp = OLED_F6x8[ch - ' '][i];
            for (j = 0; j < 8; j++) {
                if (temp & (1 << j)) {
                    OLED_DrawPoint(x + i, y + j);
                }
            }
        }
    } else {
        if (ch < ' ' || ch > '~') ch = ' ';
        OLED_ClearArea(x, y, 8, 16);  /* 先清格再画，防旧字残留重叠 */
        /* 上半部分 */
        for (i = 0; i < 8; i++) {
            for (j = 0; j < 8; j++) {
                if (OLED_F8x16[ch - ' '][i] & (1 << j)) {
                    OLED_DrawPoint(x + i, y + j);
                }
            }
        }
        /* 下半部分 */
        for (i = 0; i < 8; i++) {
            for (j = 0; j < 8; j++) {
                if (OLED_F8x16[ch - ' '][i + 8] & (1 << j)) {
                    OLED_DrawPoint(x + i, y + 8 + j);
                }
            }
        }
    }
}

/**
 * @brief 显示字符串（自动识别中英文混合）
 *        ASCII 按 size 参数指定字体，中文始终 16x16
 * @param x    字符串左上角 X 坐标
 * @param y    字符串左上角 Y 坐标
 * @param str  要显示的字符串（GB2312 编码）
 * @param size ASCII 字体：OLED_6X8 或 OLED_8X16
 */
void OLED_ShowString(u8 x, u8 y, char *str, u8 size)
{
    u8 i, j;
    u8 code *p;

    while (*str) {
        if ((u8)*str >= 0xA1) {
            p = OLED_FindChinese(str);
            if (p) {
                for (i = 0; i < 16; i++) {
                    for (j = 0; j < 8; j++) {
                        if (p[i] & (1 << j))
                            OLED_DrawPoint(x + i, y + j);
                    }
                }
                for (i = 0; i < 16; i++) {
                    for (j = 0; j < 8; j++) {
                        if (p[i + 16] & (1 << j))
                            OLED_DrawPoint(x + i, y + 8 + j);
                    }
                }
            } else {
                OLED_ShowChar(x, y, '?', OLED_8X16);
            }
            str += 2;
            x += 16;
        } else {
            OLED_ShowChar(x, y, *str, size);
            str++;
            x += (size == OLED_6X8) ? 6 : 8;
        }
    }
}


/* ========================== 数字显示 ========================== */

/**
 * @brief 显示无符号整数（右对齐，高位补 0）
 * @param x    起始 X 坐标
 * @param y    起始 Y 坐标
 * @param num  要显示的数字
 * @param len  数字位数
 * @param size 字体：OLED_6X8 或 OLED_8X16
 */
void OLED_ShowNum(u8 x, u8 y, u32 num, u8 len, u8 size)
{
    u8 buf[10];
    u8 i;

    for (i = 0; i < len; i++) {
        buf[len - 1 - i] = '0' + (num % 10);
        num /= 10;
    }
    for (i = 0; i < len; i++) {
        OLED_ShowChar(x, y, buf[i], size);
        x += size;
    }
}

/**
 * @brief 显示有符号整数（右对齐）
 * @param x    起始 X 坐标
 * @param y    起始 Y 坐标
 * @param num  要显示的有符号数字
 * @param len  数字位数（不含负号）
 * @param size 字体：OLED_6X8 或 OLED_8X16
 */
void OLED_ShowSignedNum(u8 x, u8 y, int32 num, u8 len, u8 size)
{
    if (num < 0) {
        OLED_ShowChar(x, y, '-', size);
        x += size;
        num = -num;
    }
    OLED_ShowNum(x, y, (u32)num, len, size);
}

/**
 * @brief 显示十六进制数字（右对齐，字母大写）
 * @param x    起始 X 坐标
 * @param y    起始 Y 坐标
 * @param num  要显示的数字
 * @param len  十六进制位数
 * @param size 字体：OLED_6X8 或 OLED_8X16
 */
void OLED_ShowHexNum(u8 x, u8 y, u32 num, u8 len, u8 size)
{
    u8 buf[8];
    u8 i, d;

    for (i = 0; i < len; i++) {
        d = (num >> ((len - 1 - i) * 4)) & 0x0F;
        buf[i] = (d < 10) ? ('0' + d) : ('A' + d - 10);
    }
    for (i = 0; i < len; i++) {
        OLED_ShowChar(x, y, buf[i], size);
        x += size;
    }
}

/**
 * @brief 显示无符号小数（固定小数位数，四舍五入）
 * @param x        起始 X 坐标
 * @param y        起始 Y 坐标
 * @param num      要显示的正小数
 * @param int_len  整数位数（不足补 0）
 * @param frac_len 小数位数
 * @param size     字体：OLED_6X8 或 OLED_8X16
 */
void OLED_ShowFloatNum(u8 x, u8 y, double num, u8 int_len, u8 frac_len, u8 size)
{
    u32 int_part, frac_part, pow10;
    u8  i;

    if (num < 0) num = -num;

    pow10 = 1;
    for (i = 0; i < frac_len; i++) pow10 *= 10;

    int_part  = (u32)num;
    frac_part = (u32)((num - int_part) * pow10 + 0.5);

    if (frac_part >= pow10) {
        int_part++;
        frac_part -= pow10;
    }

    OLED_ShowNum(x, y, int_part, int_len, size);
    x += int_len * size;
    OLED_ShowChar(x, y, '.', size);
    x += size;
    OLED_ShowNum(x, y, frac_part, frac_len, size);
}

/**
 * @brief 显示有符号小数（固定小数位数，四舍五入）
 * @param x        起始 X 坐标
 * @param y        起始 Y 坐标
 * @param num      要显示的小数（可正可负）
 * @param int_len  整数位数（不含负号）
 * @param frac_len 小数位数
 * @param size     字体：OLED_6X8 或 OLED_8X16
 */
void OLED_ShowSignedFloatNum(u8 x, u8 y, double num, u8 int_len, u8 frac_len, u8 size)
{
    if (num < 0) {
        OLED_ShowChar(x, y, '-', size);
        x += size;
    }
    OLED_ShowFloatNum(x, y, num, int_len, frac_len, size);
}

/* ========================== 位图 ========================== */

/**
 * @brief 显示自定义位图
 *        数据格式：纵向 8 点一字节，高位在下，从左到右再从上到下
 * @param x   位图左上角 X 坐标
 * @param y   位图左上角 Y 坐标
 * @param w   位图宽度（像素）
 * @param h   位图高度（像素）
 * @param img 位图数据指针
 */
void OLED_ShowImage(u8 x, u8 y, u8 w, u8 h, u8 *img)
{
    u8 i, j;

    for (j = 0; j < h; j++) {
        for (i = 0; i < w; i++) {
            if (img[(j / 8) * w + i] & (1 << (j & 0x07))) {
                OLED_DrawPoint(x + i, y + j);
            }
        }
    }
}

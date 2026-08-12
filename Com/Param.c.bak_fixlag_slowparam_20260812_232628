/**
 * @file    Param.c
 * @brief   电机参数保存 - EEPROM 扇区 1 (0x0200)
 * @note    布局 16 字节: 魔数2 + 上限4 + 下限4 + 预留5 + XOR校验1
 *          校验失败回默认值，不覆盖 EEPROM（下次保存时写回）
 */
#include "Param.h"
#include "EEPROM.h"

#define PARAM_MAGIC0   0x5A
#define PARAM_MAGIC1   0xA5

float g_lim_up = DEFAULT_LIM_UP;
float g_lim_dn = DEFAULT_LIM_DN;

static u8 Param_Xor(const u8 *b, u8 len)
{
    u8 i, x = 0;
    for (i = 0; i < len; i++)
        x ^= b[i];
    return x;
}

static void Param_ToBuf(u8 *b)
{
    u32 v;

    b[0] = PARAM_MAGIC0;
    b[1] = PARAM_MAGIC1;

    v = *((u32 *)&g_lim_up);
    b[2] = (u8)v;         b[3] = (u8)(v >> 8);
    b[4] = (u8)(v >> 16); b[5] = (u8)(v >> 24);

    v = *((u32 *)&g_lim_dn);
    b[6] = (u8)v;         b[7] = (u8)(v >> 8);
    b[8] = (u8)(v >> 16); b[9] = (u8)(v >> 24);

    b[10] = b[11] = b[12] = b[13] = b[14] = 0;   /* 预留 */
    b[15] = Param_Xor(b, 15);
}

void Param_Load(void)
{
    u8 b[16];
    u32 v;

    Eeprom_Read(EEPROM_ADDR_PARAM, b, 16);
    if (b[0] != PARAM_MAGIC0 || b[1] != PARAM_MAGIC1 || b[15] != Param_Xor(b, 15))
        return;                                /* 首次上电/校验失败：用默认值 */

    v = (u32)b[2] | ((u32)b[3] << 8) | ((u32)b[4] << 16) | ((u32)b[5] << 24);
    g_lim_up = *((float *)&v);
    v = (u32)b[6] | ((u32)b[7] << 8) | ((u32)b[8] << 16) | ((u32)b[9] << 24);
    g_lim_dn = *((float *)&v);
}

void Param_Save(void)
{
    u8 b[16];

    Param_ToBuf(b);
    Eeprom_EraseSector(EEPROM_ADDR_PARAM);
    Eeprom_Write(EEPROM_ADDR_PARAM, b, 16);
}
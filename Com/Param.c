/**
 * @file    Param.c
 * @brief   电机参数保存 - EEPROM 扇区 1 (0x0200)
 * @note    布局 16 字节: 魔数2 + 上限4 + 下限4 + 上缓速1 + 下缓速1
 *          + 上缓距1 + 下缓距1 + 运行速1 + XOR校验1
 *          校验失败回默认值，不覆盖 EEPROM（下次保存时写回）
 */
#include "Param.h"
#include "EEPROM.h"

#define PARAM_MAGIC0   0x5A
#define PARAM_MAGIC1   0xA5

float g_lim_up = DEFAULT_LIM_UP;
float g_lim_dn = DEFAULT_LIM_DN;
u8 g_slow_up_spd  = DEFAULT_SLOW_SPD;
u8 g_slow_dn_spd  = DEFAULT_SLOW_SPD;
u8 g_slow_up_dist = DEFAULT_SLOW_DIST;
u8 g_slow_dn_dist = DEFAULT_SLOW_DIST;
u8 g_run_spd      = DEFAULT_RUN_SPD;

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

    b[10] = g_slow_up_spd;
    b[11] = g_slow_dn_spd;
    b[12] = g_slow_up_dist;
    b[13] = g_slow_dn_dist;
    b[14] = g_run_spd;
    b[15] = Param_Xor(b, 15);
}

void Param_Load(void)
{
    u8 b[16];
    u32 v;

    Eeprom_Read(EEPROM_ADDR_PARAM, b, 16);
    if (b[0] != PARAM_MAGIC0 || b[1] != PARAM_MAGIC1 ||
        b[15] != Param_Xor(b, 15))
    {
        g_lim_up = DEFAULT_LIM_UP;
        g_lim_dn = DEFAULT_LIM_DN;
        g_slow_up_spd  = DEFAULT_SLOW_SPD;
        g_slow_dn_spd  = DEFAULT_SLOW_SPD;
        g_slow_up_dist = DEFAULT_SLOW_DIST;
        g_slow_dn_dist = DEFAULT_SLOW_DIST;
        g_run_spd      = DEFAULT_RUN_SPD;
        return;
    }

    /* 速度/距离字节：旧版本 EEPROM 预留区全 0，读回 0 视为无效，回默认值 */
    g_slow_up_spd  = (b[10] == 0) ? DEFAULT_SLOW_SPD  : b[10];
    g_slow_dn_spd  = (b[11] == 0) ? DEFAULT_SLOW_SPD  : b[11];
    g_slow_up_dist = (b[12] == 0) ? DEFAULT_SLOW_DIST : b[12];
    g_slow_dn_dist = (b[13] == 0) ? DEFAULT_SLOW_DIST : b[13];
    g_run_spd      = (b[14] == 0) ? DEFAULT_RUN_SPD   : b[14];
}

void Param_Save(void)
{
    u8 b[16];

    Param_ToBuf(b);
    Eeprom_EraseSector(EEPROM_ADDR_PARAM);
    Eeprom_Write(EEPROM_ADDR_PARAM, b, 16);
}
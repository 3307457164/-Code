/**
 * @file    Param.c
 * @brief   电机参数保存 - EEPROM 扇区 1 (0x0200)
 * @note    布局 16 字节: 魔数2 + 上限4 + 下限4 + 上缓速1 + 下缓速1
 *          + 上缓距1 + 下缓距1 + 运行速1 + XOR校验1
 *          校验失败回默认值，不覆盖 EEPROM（下次保存时写回）
 */
#include "Param.h"
#include "EEPROM.h"

#define PARAM_LANG_OFFSET 18   /* 语言标志：参数记录后单独 1 字节 */
extern u8 g_lang_cn;           /* 1=中文 0=英文，定义在 StateMachine_Setup.c */

#define PARAM_MAGIC0   0x5A
#define PARAM_MAGIC1   0xA5

float g_lim_up = DEFAULT_LIM_UP;
float g_lim_dn = DEFAULT_LIM_DN;
u8 g_slow_up_spd  = DEFAULT_SLOW_SPD;
u8 g_slow_dn_spd  = DEFAULT_SLOW_SPD;
u8 g_slow_up_dist = DEFAULT_SLOW_DIST;
u8 g_slow_dn_dist = DEFAULT_SLOW_DIST;
u8 g_run_spd      = DEFAULT_RUN_SPD;
u16 g_door_height_cm = DEFAULT_DOOR_HEIGHT_CM;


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

    /* 门高，u16 小端 */
    b[15] = (u8)g_door_height_cm;
    b[16] = (u8)(g_door_height_cm >> 8);

    b[17] = Param_Xor(b, 17);
}

void Param_Load(void)
{
    u8 b[18];
    u8 lang;
    u32 v;

    Eeprom_Read(EEPROM_ADDR_PARAM, b, 18);
    lang = Eeprom_ReadByte(EEPROM_ADDR_PARAM + PARAM_LANG_OFFSET);
    if (lang <= 1)
        g_lang_cn = lang;

    if (b[0] != PARAM_MAGIC0 || b[1] != PARAM_MAGIC1 ||
        b[17] != Param_Xor(b, 17))
    {
        g_lim_up = DEFAULT_LIM_UP;
        g_lim_dn = DEFAULT_LIM_DN;
        g_slow_up_spd  = DEFAULT_SLOW_SPD;
        g_slow_dn_spd  = DEFAULT_SLOW_SPD;
        g_slow_up_dist = DEFAULT_SLOW_DIST;
        g_slow_dn_dist = DEFAULT_SLOW_DIST;
        g_run_spd      = DEFAULT_RUN_SPD;
        g_door_height_cm = DEFAULT_DOOR_HEIGHT_CM;
        return;
    }

    v = (u32)b[2] | ((u32)b[3] << 8) | ((u32)b[4] << 16) | ((u32)b[5] << 24);
    g_lim_up = *((float *)&v);

    v = (u32)b[6] | ((u32)b[7] << 8) | ((u32)b[8] << 16) | ((u32)b[9] << 24);
    g_lim_dn = *((float *)&v);

    g_slow_up_spd  = (b[10] == 0) ? DEFAULT_SLOW_SPD  : b[10];
    g_slow_dn_spd  = (b[11] == 0) ? DEFAULT_SLOW_SPD  : b[11];
    g_slow_up_dist = (b[12] == 0) ? DEFAULT_SLOW_DIST : b[12];
    g_slow_dn_dist = (b[13] == 0) ? DEFAULT_SLOW_DIST : b[13];
    g_run_spd      = (b[14] == 0) ? DEFAULT_RUN_SPD   : b[14];

    g_door_height_cm = (u16)b[15] | ((u16)b[16] << 8);
    if (g_door_height_cm < 50 || g_door_height_cm > 999)
        g_door_height_cm = DEFAULT_DOOR_HEIGHT_CM;
}

void Param_Save(void)
{
    u8 b[18];

    Param_ToBuf(b);
    Eeprom_EraseSector(EEPROM_ADDR_PARAM);
    Eeprom_Write(EEPROM_ADDR_PARAM, b, 18);
    Eeprom_WriteByte(EEPROM_ADDR_PARAM + PARAM_LANG_OFFSET, g_lang_cn ? 1 : 0);
}

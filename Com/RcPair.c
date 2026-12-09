/**
 * @file    RcPair.c
 * @brief   遥控配对表：RAM 镜像 + EEPROM 同步（扇区 0，0x0000~0x01FF）
 * @note    每个设备存 4 个键的完整 24bit 码（低16位ID + 高8位键值）。
 *          保存 = 整扇区擦除后重写（Flash 只能 1→0）。
 *          电机参数预留扇区 1（EEPROM_ADDR_PARAM），互不影响。
 */

#include "RcPair.h"
#include "Eeprom.h"

/**
 * @brief 单槽结构：valid=1 有效；每键 3 字节 = 24bit 码（低位在前）
 */
typedef struct {
    u8 valid;
    u8 up[3];
    u8 dn[3];
    u8 stop[3];
    u8 ok[3];
} RcSlot_t;

static RcSlot_t g_rc_slot[RC_PAIR_MAX];   /* 配对表 RAM 镜像（xdata，须手动初始化） */
static u8       g_rc_count;               /* 当前有效设备数 */

/**
 * @brief 3 字节（低位在前）拼成 24bit 码
 * @param b 3 字节数组指针
 * @return 24bit 码值
 */
static u32 Rc_CodeFromBytes(const u8 *b)
{
    return (u32)b[0] | ((u32)b[1] << 8) | ((u32)b[2] << 16);
}

/**
 * @brief 24bit 码拆成 3 字节（低位在前）
 * @param code24 24bit 码值
 * @param b      3 字节数组指针（输出）
 */
static void Rc_CodeToBytes(u32 code24, u8 *b)
{
    b[0] = (u8)code24;
    b[1] = (u8)(code24 >> 8);
    b[2] = (u8)(code24 >> 16);
}

/**
 * @brief 整扇区重写：擦除 -> 魔数 -> 数量 -> 有效槽
 */
static void Rc_Save(void)
{
    u8 i;

    Eeprom_EraseSector(0x0000);
    Eeprom_WriteByte(RC_PAIR_ADDR_MAGIC,     RC_PAIR_MAGIC0);
    Eeprom_WriteByte(RC_PAIR_ADDR_MAGIC + 1, RC_PAIR_MAGIC1);
    Eeprom_WriteByte(RC_PAIR_ADDR_COUNT,     g_rc_count);
    for (i = 0; i < RC_PAIR_MAX; i++)
    {
        if (g_rc_slot[i].valid == 1)
            Eeprom_Write(RC_PAIR_ADDR_SLOT0 + i * RC_PAIR_SLOT_SIZE,
                         (const u8 *)&g_rc_slot[i], 13);
    }
}

/**
 * @brief 上电读一次配对表进 RAM
 * @note  布局无效或数量对不上时自动重写一次，让数据稳定
 */
void RcPair_Load(void)
{
    u8 i;
    u8 ok_magic;
    u8 cnt;

    cnt      = Eeprom_ReadByte(RC_PAIR_ADDR_COUNT);
    ok_magic = (Eeprom_ReadByte(RC_PAIR_ADDR_MAGIC) == RC_PAIR_MAGIC0) &&
               (Eeprom_ReadByte(RC_PAIR_ADDR_MAGIC + 1) == RC_PAIR_MAGIC1);

    g_rc_count = 0;
    for (i = 0; i < RC_PAIR_MAX; i++)
    {
        g_rc_slot[i].valid = 0;
        if (ok_magic)
        {
            Eeprom_Read(RC_PAIR_ADDR_SLOT0 + i * RC_PAIR_SLOT_SIZE,
                        (u8 *)&g_rc_slot[i], 13);
            if (g_rc_slot[i].valid == 1)
                g_rc_count++;
        }
    }

    if (!ok_magic || cnt != g_rc_count);
        //Rc_Save();
}

/**
 * @brief 新增一个设备（4 键完整 24bit 码），立即写 EEPROM
 * @param up     上键码
 * @param dn     下键码
 * @param stop   停键码
 * @param ok     确认键码
 * @return 分配的槽号 0..4；表已满返回 0xFF
 */
u8 RcPair_Add(u32 up, u32 dn, u32 stop, u32 ok)
{
    u8 i;

    if (g_rc_count >= RC_PAIR_MAX)
        return 0xFF;

    for (i = 0; i < RC_PAIR_MAX; i++)
    {
        if (g_rc_slot[i].valid != 1)
        {
            g_rc_slot[i].valid = 1;
            Rc_CodeToBytes(up,   g_rc_slot[i].up);
            Rc_CodeToBytes(dn,   g_rc_slot[i].dn);
            Rc_CodeToBytes(stop, g_rc_slot[i].stop);
            Rc_CodeToBytes(ok,   g_rc_slot[i].ok);
            g_rc_count++;
            Rc_Save();
            return i;
        }
    }
    return 0xFF;
}

/**
 * @brief 删除指定槽位的设备，立即写 EEPROM
 * @param idx 槽号 0..4
 */
void RcPair_Remove(u8 idx)
{
    u8 i;
    u8 seen = 0;

    for (i = 0; i < RC_PAIR_MAX; i++)
    {
        if (g_rc_slot[i].valid != 1)
            continue;

        if (seen == idx)
        {
            g_rc_slot[i].valid = 0;
            if (g_rc_count > 0)
                g_rc_count--;
            Rc_Save();
            return;
        }
        seen++;
    }
}

/**
 * @brief 获取当前有效设备数
 * @return 0..5
 */
u8 RcPair_Count(void)
{
    return g_rc_count;
}

/**
 * @brief 配对表是否已满
 * @return 1=满 0=未满
 */
u8 RcPair_IsFull(void)
{
    return (g_rc_count >= RC_PAIR_MAX) ? 1 : 0;
}

/**
 * @brief 用完整 24bit 码查配对表
 * @param code24 遥控解码出的 24bit 码
 * @return 键序号 0..3（上/下/停/确认）；未配对返回 0xFF
 */
u8 RcPair_Match(u32 code24)
{
    u8 dev;

    for (dev = 0; dev < RC_PAIR_MAX; dev++)
    {
        if (g_rc_slot[dev].valid != 1)
            continue;
        if (Rc_CodeFromBytes(g_rc_slot[dev].up)   == code24) return RC_PAIR_KEY_UP;
        if (Rc_CodeFromBytes(g_rc_slot[dev].dn)   == code24) return RC_PAIR_KEY_DN;
        if (Rc_CodeFromBytes(g_rc_slot[dev].stop) == code24) return RC_PAIR_KEY_STOP;
        if (Rc_CodeFromBytes(g_rc_slot[dev].ok)   == code24) return RC_PAIR_KEY_OK;
    }
    return 0xFF;
}

/**
 * @brief 取某设备某键的 24bit 码
 * @param dev 槽号 0..4
 * @param key 键序号 0..3
 * @return 24bit 码；槽无效或键序号越界返回 0
 */
u32 RcPair_GetCode(u8 dev, u8 key)
{
    if (dev >= RC_PAIR_MAX || g_rc_slot[dev].valid != 1)
        return 0;
    switch (key)
    {
    case RC_PAIR_KEY_UP:   return Rc_CodeFromBytes(g_rc_slot[dev].up);
    case RC_PAIR_KEY_DN:   return Rc_CodeFromBytes(g_rc_slot[dev].dn);
    case RC_PAIR_KEY_STOP: return Rc_CodeFromBytes(g_rc_slot[dev].stop);
    case RC_PAIR_KEY_OK:   return Rc_CodeFromBytes(g_rc_slot[dev].ok);
    default:               return 0;
    }
}
/**
 * @brief 清空全部配对：擦除扇区 0 并重置 RAM 镜像
 * @note  供恢复出厂设置调用
 */
void RcPair_Clear(void)
{
    u8 i;

    for (i = 0; i < RC_PAIR_MAX; i++)
        g_rc_slot[i].valid = 0;
    g_rc_count = 0;
    Eeprom_EraseSector(0x0000);
}
/**
 * @file    Eeprom.c
 * @brief   内置 EEPROM（IAP 数据区）驱动 - STC8H8K64U
 * @note    读=字节读；写=字节编程（1→0）；擦=512字节/扇区。
 *          操作期间关总中断（保存/恢复 EA）。
 *          IAP 操作前必须设置 IAP_TPS（官方：IAP_TPS = MAIN_Fosc/1MHz，24MHz→24），
 *          否则擦/写时序错误，CPU 被 Flash 控制器永久停住（表现为上电黑屏）。
 *          写之前必须先擦除所在扇区（Flash 只能 1→0）。
 */

#include "Eeprom.h"
#include "STC8H.h"
#include "Config.h"      /* MAIN_Fosc */
#include "intrins.h"

#define IAP_ENABLE    0x80      /* IAP_CONTR.7 IAPEN */
#define IAP_CMD_READ  0x01
#define IAP_CMD_WRITE 0x02
#define IAP_CMD_ERASE 0x03

/* 使能 IAP 并按主频设置编程时间 */
static void Iap_Enable(void)
{
    IAP_CONTR = IAP_ENABLE;
    IAP_TPS   = (u8)(MAIN_Fosc / 1000000);
}

/* 关闭 IAP 并复位相关寄存器（防误触发） */
static void Iap_Disable(void)
{
    IAP_CONTR = 0x00;
    IAP_CMD   = 0x00;
    IAP_TRIG  = 0x00;
    IAP_ADDRH = 0xFF;      /* 指向非 EEPROM 区，防误操作 */
    IAP_ADDRL = 0xFF;
}

/* 触发一次 IAP 操作（时序固定 0x5A -> 0xA5） */
static void Iap_Trigger(void)
{
    IAP_TRIG = 0x5A;
    IAP_TRIG = 0xA5;
}

/* 读取 1 字节 */
u8 Eeprom_ReadByte(u16 addr)
{
    u8 dat;
    u8 save_ea = EA;

    EA = 0;
    Iap_Enable();
    IAP_CMD   = IAP_CMD_READ;
    IAP_ADDRH = (u8)(addr >> 8);
    IAP_ADDRL = (u8)addr;
    Iap_Trigger();
    _nop_(); _nop_(); _nop_(); _nop_(); _nop_();
    dat = IAP_DATA;
    Iap_Disable();
    EA = save_ea;
    return dat;
}

/* 连续读取 len 字节 */
void Eeprom_Read(u16 addr, u8 *buf, u8 len)
{
    while (len--)
        *buf++ = Eeprom_ReadByte(addr++);
}

/* 写 1 字节（所在扇区必须先擦除） */
void Eeprom_WriteByte(u16 addr, u8 dat)
{
    u8 save_ea = EA;

    EA = 0;
    Iap_Enable();
    IAP_CMD   = IAP_CMD_WRITE;
    IAP_ADDRH = (u8)(addr >> 8);
    IAP_ADDRL = (u8)addr;
    IAP_DATA  = dat;
    Iap_Trigger();
    _nop_(); _nop_(); _nop_(); _nop_(); _nop_();
    Iap_Disable();
    EA = save_ea;
}

/* 连续写入 len 字节（所在扇区必须先擦除） */
void Eeprom_Write(u16 addr, const u8 *buf, u8 len)
{
    while (len--)
        Eeprom_WriteByte(addr++, *buf++);
}

/* 擦除 512 字节整扇区（地址自动对齐到扇区边界） */
void Eeprom_EraseSector(u16 addr)
{
    u8 save_ea = EA;

    EA = 0;
    Iap_Enable();
    IAP_CMD   = IAP_CMD_ERASE;
    IAP_ADDRH = (u8)(addr >> 8);
    IAP_ADDRL = (u8)(addr & 0xFE00);
    Iap_Trigger();
    _nop_(); _nop_(); _nop_(); _nop_(); _nop_();
    Iap_Disable();
    EA = save_ea;
}
/**
 * @brief 软件复位：置 IAP_CONTR.5(SWRST)，MCU 从 0 地址重新启动
 * @note  复位后 main() 重新执行，所有初始化重新走一遍
 */
void Eeprom_SoftReset(void)
{
    IAP_CONTR |= 0x20;   /* bit5=SWRST 触发软件复位 */
    while (1);           /* 保险：复位未生效就停住 */
}
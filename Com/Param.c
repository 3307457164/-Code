/**
 * @file    Param.c
 * @brief   电机参数保存 - EEPROM 扇区 1 (0x0200)
 * @note    所有参数合并为一个 46 字节记录：
 *          魔数2 + 编码器参数 + 语言 + 控制模式 + 限位参数 + XOR校验
 */
#include "Param.h"
#include "EEPROM.h"

#define PARAM_SIZE     46
#define PARAM_MAGIC0   0x5A
#define PARAM_MAGIC1   0xA5
#define PARAM_FLAG_INTERLOCK_OFF 0x10

/* b[19] 高 2 位：编码器上下限位已标定标记（低 1 位仍是 g_boot_flag） */
#define PARAM_FLAG_LIM_UP  0x40   /* bit6：上限位角度已设过 */
#define PARAM_FLAG_LIM_DN  0x20   /* bit5：下限位角度已设过 */
#define PARAM_FLAG_LOCK    0x80   /* bit7：许可锁定，1=禁止启动 */

extern u8 g_lang_cn;   /* 1=中文 0=英文 */

float g_lim_up = DEFAULT_LIM_UP;
float g_lim_dn = DEFAULT_LIM_DN;
u8 g_slow_up_spd  = DEFAULT_SLOW_SPD;
u8 g_slow_dn_spd  = DEFAULT_SLOW_SPD;
u8 g_slow_up_dist = DEFAULT_SLOW_DIST;
u8 g_slow_dn_dist = DEFAULT_SLOW_DIST;
u8 g_run_spd      = DEFAULT_RUN_SPD;
u16 g_door_height_cm = DEFAULT_DOOR_HEIGHT_CM;

u8 g_control_mode = CONTROL_ENCODER;
u8 g_boot_flag    = 0;
u8 g_interlock_enabled = 1;
u8 g_motor_rev    = 0;   /* 1=反向安装(左装) */
u8 g_enc_lim_up_set = 0;  /* 编码器上限位角度已设过（持久化） */
u8 g_enc_lim_dn_set = 0;  /* 编码器下限位角度已设过（持久化） */
u8 g_license_unlocked = 1; /* 出厂默认允许运行，后台可下发 LOCK */

u16 g_limit_door_height_cm = DEFAULT_DOOR_HEIGHT_CM;
u16 g_limit_slow_up_cm     = DEFAULT_SLOW_DIST;
u16 g_limit_slow_dn_cm     = DEFAULT_SLOW_DIST;
u8  g_limit_run_spd        = 60;
u8  g_limit_slow_up_spd    = 30;
u8  g_limit_slow_dn_spd    = 30;
u8  g_limit_cal_spd        = DEFAULT_LIM_CAL_SPD;

u16 g_limit_slow_up_ratio    = 0;
u16 g_limit_slow_dn_ratio    = 0;
u32 g_limit_slow_up_total_ms = 0;
u32 g_limit_slow_dn_total_ms = 0;
u8  g_limit_slow_up_freq     = 50;
u8  g_limit_slow_dn_freq     = 50;

/**
 * @brief 限位角避开 0/360 边界值
 * @note  VFD 实测：target=0 会立即停，target=360 会中途反向/提前停，
 *        0 与 360 都归一化到内侧小偏移，物理误差可忽略
 */
void Param_NormalizeLimits(void)
{
    if (g_lim_up >= 360.0f)
        g_lim_up = 359.9f;
    else if (g_lim_up <= 0.0f)
        g_lim_up = 0.1f;

    if (g_lim_dn >= 360.0f)
        g_lim_dn = 359.9f;
    else if (g_lim_dn <= 0.0f)
        g_lim_dn = 0.1f;
}

/* 显示用角度：反向安装(左装)时编码器物理角度方向相反，
 * 显示层镜像为"上行增大/下行减小"，便于观察；存储与控制仍用物理角度 */
float Param_AngleView(float raw)
{
    float a = raw;

    if (g_motor_rev)
    {
        a = 360.0f - raw;
        if (a >= 360.0f)
            a -= 360.0f;
        else if (a < 0.0f)
            a += 360.0f;
    }
    return a;
}


/* 编码器模式：上下限位都设过才算已标定，未标定禁止 Work 启动/开机引导进 Setup */
u8 Param_LimCalibrated(void)
{
    return (g_enc_lim_up_set && g_enc_lim_dn_set) ? 1 : 0;
}
/**
 * @brief Set motor direction and invalidate old travel calibration.
 */
void Param_SetMotorDir(u8 rev)
{
    rev = rev ? 1 : 0;
    if (g_motor_rev == rev)
        return;

    g_motor_rev = rev;
    g_enc_lim_up_set = 0;
    g_enc_lim_dn_set = 0;
    g_limit_slow_up_total_ms = 0;
    g_limit_slow_dn_total_ms = 0;
    g_limit_slow_up_ratio = 0;
    g_limit_slow_dn_ratio = 0;
}
/*对需要存储的数据做一个校验字节 上电取出数据的时候的时候会再算一遍再和存储的校验数据比对*/
static u8 Param_Xor(const u8 *b, u8 len)
{
    u8 i, x = 0;
    for (i = 0; i < len; i++)
        x ^= b[i];
    return x;
}

/*把参数组装装入buf数组(包括校验数据)*/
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

    b[15] = (u8)g_door_height_cm;
    b[16] = (u8)(g_door_height_cm >> 8);

    b[17] = g_lang_cn ? 1 : 0;
    b[18] = g_control_mode;
    /* b[19]：bit0=模式选择，bit5/6=上下限位标定，bit7=许可锁定 */
    b[19] = (u8)(g_boot_flag |
                 (g_enc_lim_up_set ? PARAM_FLAG_LIM_UP : 0) |
                 (g_enc_lim_dn_set ? PARAM_FLAG_LIM_DN : 0) |
                 (g_license_unlocked ? 0 : PARAM_FLAG_LOCK) |
                 (g_interlock_enabled ? 0 : PARAM_FLAG_INTERLOCK_OFF));

    b[20] = (u8)g_limit_door_height_cm;
    b[21] = (u8)(g_limit_door_height_cm >> 8);

    b[22] = (u8)g_limit_slow_up_cm;
    b[23] = (u8)(g_limit_slow_up_cm >> 8);

    b[24] = (u8)g_limit_slow_dn_cm;
    b[25] = (u8)(g_limit_slow_dn_cm >> 8);

    b[26] = g_limit_run_spd;
    b[27] = g_limit_slow_up_spd;
    b[28] = g_limit_slow_dn_spd;

    b[29] = (u8)g_limit_slow_up_ratio;
    b[30] = (u8)(g_limit_slow_up_ratio >> 8);
    b[31] = (u8)g_limit_slow_dn_ratio;
    b[32] = (u8)(g_limit_slow_dn_ratio >> 8);

    b[33] = (u8)g_limit_slow_up_total_ms;
    b[34] = (u8)(g_limit_slow_up_total_ms >> 8);
    b[35] = (u8)(g_limit_slow_up_total_ms >> 16);
    b[36] = (u8)(g_limit_slow_up_total_ms >> 24);

    b[37] = (u8)g_limit_slow_dn_total_ms;
    b[38] = (u8)(g_limit_slow_dn_total_ms >> 8);
    b[39] = (u8)(g_limit_slow_dn_total_ms >> 16);
    b[40] = (u8)(g_limit_slow_dn_total_ms >> 24);

    b[41] = g_limit_slow_up_freq;
    b[42] = g_limit_slow_dn_freq;
    b[43] = g_motor_rev;
    b[44] = g_limit_cal_spd;  /* 限位模式行程标定速度 */

    b[45] = Param_Xor(b, 45);
}

/*上电后把EEPROM数据取出装载到程序运行全局变量中*/
void Param_Load(void)
{
    u8 b[PARAM_SIZE];
    u32 v;

    Eeprom_Read(EEPROM_ADDR_PARAM, b, PARAM_SIZE);

    if (b[0] != PARAM_MAGIC0 || b[1] != PARAM_MAGIC1 ||
        b[45] != Param_Xor(b, 45))
    {
        g_lim_up = DEFAULT_LIM_UP;
        g_lim_dn = DEFAULT_LIM_DN;
        g_slow_up_spd  = DEFAULT_SLOW_SPD;
        g_slow_dn_spd  = DEFAULT_SLOW_SPD;
        g_slow_up_dist = DEFAULT_SLOW_DIST;
        g_slow_dn_dist = DEFAULT_SLOW_DIST;
        g_run_spd      = DEFAULT_RUN_SPD;
        g_door_height_cm = DEFAULT_DOOR_HEIGHT_CM;

        g_lang_cn       = 1;
        g_control_mode  = CONTROL_ENCODER;
        g_boot_flag     = 0;
        g_motor_rev     = 0;
        g_enc_lim_up_set = 0;
        g_enc_lim_dn_set = 0;
        g_license_unlocked = 1;
        g_interlock_enabled = 1;

        g_limit_door_height_cm = DEFAULT_DOOR_HEIGHT_CM;
        g_limit_slow_up_cm     = DEFAULT_SLOW_DIST;
        g_limit_slow_dn_cm     = DEFAULT_SLOW_DIST;
        g_limit_run_spd        = 60;
        g_limit_slow_up_spd    = 30;
        g_limit_slow_dn_spd    = 30;
        g_limit_cal_spd        = DEFAULT_LIM_CAL_SPD;

        g_limit_slow_up_ratio    = 0;
        g_limit_slow_dn_ratio    = 0;
        g_limit_slow_up_total_ms = 0;
        g_limit_slow_dn_total_ms = 0;
        g_limit_slow_up_freq     = 50;
        g_limit_slow_dn_freq     = 50;
        Param_NormalizeLimits();
        return;
    }

    v = (u32)b[2] | ((u32)b[3] << 8) | ((u32)b[4] << 16) | ((u32)b[5] << 24);
    g_lim_up = *((float *)&v);

    v = (u32)b[6] | ((u32)b[7] << 8) | ((u32)b[8] << 16) | ((u32)b[9] << 24);
    g_lim_dn = *((float *)&v);
    Param_NormalizeLimits();

    g_slow_up_spd  = (b[10] == 0) ? DEFAULT_SLOW_SPD  : b[10];
    g_slow_dn_spd  = (b[11] == 0) ? DEFAULT_SLOW_SPD  : b[11];
    g_slow_up_dist = (b[12] < 20) ? DEFAULT_SLOW_DIST : ((b[12] > 100) ? 100 : b[12]);
    g_slow_dn_dist = (b[13] < 20) ? DEFAULT_SLOW_DIST : ((b[13] > 100) ? 100 : b[13]);
    g_run_spd      = (b[14] == 0) ? DEFAULT_RUN_SPD   : b[14];

    g_door_height_cm = (u16)b[15] | ((u16)b[16] << 8);
    if (g_door_height_cm < 50 || g_door_height_cm > 999)
        g_door_height_cm = DEFAULT_DOOR_HEIGHT_CM;

    g_lang_cn = (b[17] <= 1) ? b[17] : 1;
    g_control_mode = (b[18] <= 1) ? b[18] : CONTROL_ENCODER;
    g_boot_flag       = (u8)(b[19] & 0x01);      /* 低 1 位：是否已选过模式 */
    g_enc_lim_up_set  = (b[19] & PARAM_FLAG_LIM_UP) ? 1 : 0;
    g_enc_lim_dn_set  = (b[19] & PARAM_FLAG_LIM_DN) ? 1 : 0;
    g_license_unlocked = (b[19] & PARAM_FLAG_LOCK) ? 0 : 1;
    g_interlock_enabled = (b[19] & PARAM_FLAG_INTERLOCK_OFF) ? 0 : 1;

    g_limit_door_height_cm = (u16)b[20] | ((u16)b[21] << 8);
    g_limit_slow_up_cm     = (u16)b[22] | ((u16)b[23] << 8);
    g_limit_slow_dn_cm     = (u16)b[24] | ((u16)b[25] << 8);

    g_limit_run_spd     = b[26];
    g_limit_slow_up_spd = b[27];
    g_limit_slow_dn_spd = b[28];
    g_limit_cal_spd     = b[44];

    g_limit_slow_up_ratio    = (u16)b[29] | ((u16)b[30] << 8);
    g_limit_slow_dn_ratio    = (u16)b[31] | ((u16)b[32] << 8);
    g_limit_slow_up_total_ms = (u32)b[33] | ((u32)b[34] << 8) | ((u32)b[35] << 16) | ((u32)b[36] << 24);
    g_limit_slow_dn_total_ms = (u32)b[37] | ((u32)b[38] << 8) | ((u32)b[39] << 16) | ((u32)b[40] << 24);
    g_limit_slow_up_freq     = b[41];
    g_limit_slow_dn_freq     = b[42];
    g_motor_rev              = (b[43] <= 1) ? b[43] : 0;

    if (g_limit_slow_up_ratio > 1000)
        g_limit_slow_up_ratio = 0;
    if (g_limit_slow_dn_ratio > 1000)
        g_limit_slow_dn_ratio = 0;
    if (g_limit_slow_up_freq == 0 || g_limit_slow_up_freq > 100)
        g_limit_slow_up_freq = 50;
    if (g_limit_slow_dn_freq == 0 || g_limit_slow_dn_freq > 100)
        g_limit_slow_dn_freq = 50;

    if (g_limit_door_height_cm < 50 || g_limit_door_height_cm > 999)
        g_limit_door_height_cm = DEFAULT_DOOR_HEIGHT_CM;
    if (g_limit_slow_up_cm < DEFAULT_SLOW_DIST)
        g_limit_slow_up_cm = DEFAULT_SLOW_DIST;
    else if (g_limit_slow_up_cm > 100)
        g_limit_slow_up_cm = 100;
    if (g_limit_slow_dn_cm < DEFAULT_SLOW_DIST)
        g_limit_slow_dn_cm = DEFAULT_SLOW_DIST;
    else if (g_limit_slow_dn_cm > 100)
        g_limit_slow_dn_cm = 100;

    if (g_limit_run_spd == 0 || g_limit_run_spd > 100)
        g_limit_run_spd = 60;
    if (g_limit_slow_up_spd == 0 || g_limit_slow_up_spd > 100)
        g_limit_slow_up_spd = 30;
    if (g_limit_slow_dn_spd == 0 || g_limit_slow_dn_spd > 100)
        g_limit_slow_dn_spd = 30;
    if (g_limit_cal_spd == 0 || g_limit_cal_spd > 100)
        g_limit_cal_spd = DEFAULT_LIM_CAL_SPD;
}

/*参数保存 触发一次保存存所有数据*/
void Param_Save(void)
{
    u8 b[PARAM_SIZE];

    Param_ToBuf(b);
    Eeprom_EraseSector(EEPROM_ADDR_PARAM);
    Eeprom_Write(EEPROM_ADDR_PARAM, b, PARAM_SIZE);
}

u8 Param_LicenseUnlocked(void)
{
    return g_license_unlocked ? 1 : 0;
}

void Param_SetLicenseUnlocked(u8 unlocked)
{
    unlocked = unlocked ? 1 : 0;
    if (g_license_unlocked == unlocked)
        return;

    g_license_unlocked = unlocked;
    Param_Save();
}

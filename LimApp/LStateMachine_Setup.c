#include "LStateMachine_Setup.h"
#include "LStateMachine_Learn.h"
#include "LStateMachine_Memory.h"
#include "OLED.h"
#include "Param.h"
#include "Eeprom.h"
#include "RcPair.h"

extern u8 g_lang_cn;

#define LSETUP_ITEM_SIZE  10
#define LSETUP_PAGE_SIZE  3
#define LSETUP_ROW_H      16
#define LSETUP_LIST_Y     16

#define LSETUP_EDIT_NONE    0
#define LSETUP_EDIT_HEIGHT  1
#define LSETUP_EDIT_SPEED   2
#define LSETUP_EDIT_SLOW_CM 3

#define LSETUP_HEIGHT_MIN   50
#define LSETUP_HEIGHT_MAX   999
#define LSETUP_SPEED_MAX_INDEX 9

typedef struct {
    const char *name_cn;
    const char *name_en;
    u8  type;
} LSetupItem_t;

static const LSetupItem_t code g_lsetup_menu[] = {
    {"门高",         "DoorH",      LSETUP_EDIT_HEIGHT},
    {"运行速度",     "RunSpd",     LSETUP_EDIT_SPEED},
    {"行程标定",     "TravelCal",  LSETUP_EDIT_NONE},
    {"上缓行高度",   "UpSlowH",    LSETUP_EDIT_SLOW_CM},
    {"下缓行高度",   "DnSlowH",    LSETUP_EDIT_SLOW_CM},
    {"上缓行速度",   "UpSlowSpd",  LSETUP_EDIT_SPEED},
    {"下缓行速度",   "DnSlowSpd",  LSETUP_EDIT_SPEED},
    {"遥控配对",     "RemotePair", LSETUP_EDIT_NONE},
    {"语言切换",     "Language",   LSETUP_EDIT_NONE},
    {"恢复出厂",     "FactoryReset", LSETUP_EDIT_NONE},
};

static u8  g_lsetup_index;
static u8  g_lsetup_mode;      /* 0=菜单 1=编辑 */
static u8  g_lsetup_lang;      /* 1=语言切换子界面 */
static u8  g_lsetup_save_show; /* 1=显示保存提示 */
static u16 g_lsetup_save_tick; /* 保存提示计数 */
static u8  g_edit_type;
static u8  g_lsetup_keep_index; /* 1=从记忆/配对返回保留菜单位置 */
static u8  g_lsetup_reset;        /* 1=恢复出厂确认界面 */

/* 待保存限位参数：长按确认前不参与 Work/Running */
static u16 g_pend_limit_door_height_cm;
static u8  g_pend_limit_run_spd;
static u8  g_pend_limit_slow_up_spd;
static u8  g_pend_limit_slow_dn_spd;
static u16 g_pend_limit_slow_up_cm;
static u16 g_pend_limit_slow_dn_cm;

/* ---- 速度滚轮状态 ---- */
static const u8 code g_tbl_speed[] = {10,20,30,40,50,60,70,80,90,100};
static const u8 code *g_edit_tbl;
static u8   g_edit_tbl_max;
static u8   g_edit_unit;
static u8   g_spd_index;
static u8   g_spd_target;
static u8   g_spd_off;
static u8   g_spd_act;
static int8 g_spd_pending;
static int8 g_spd_dir;
static char g_spd_str[6];
static u8 xdata g_txt_bmp[80];

/* ---- 门高编辑状态 ---- */
static u16 g_height_val;
static u16 g_slow_cm_val;   /* 上/下缓行高度编辑值 */
static u8  g_slow_cm_up;    /* 1=编辑上缓行 0=编辑下缓行 */

static const char *LSetup_ItemName(u8 idx)
{
    return g_lang_cn ? g_lsetup_menu[idx].name_cn : g_lsetup_menu[idx].name_en;
}

/**
 * @brief 画 Setup 菜单
 */
static void LSetup_DrawMenu(void)
{
    u8 i, idx, y;

    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, GearIcon);
    OLED_ShowString(96, 0, (char *)(g_lang_cn ? "设置" : "Setup"), OLED_8X16);

    for (i = 0; i < LSETUP_PAGE_SIZE; i++)
    {
        idx = (g_lsetup_index / LSETUP_PAGE_SIZE) * LSETUP_PAGE_SIZE + i;
        if (idx >= LSETUP_ITEM_SIZE)
            break;
        y = LSETUP_LIST_Y + i * LSETUP_ROW_H;
        OLED_ShowString(16, y, (char *)LSetup_ItemName(idx), OLED_8X16);
    }

    y = (u8)(LSETUP_LIST_Y + (g_lsetup_index % LSETUP_PAGE_SIZE) * LSETUP_ROW_H);
    OLED_ReverseArea(0, y, 128, LSETUP_ROW_H);
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 画保存提示
 */
static void LSetup_DrawSave(void)
{
    OLED_Clear();
    OLED_ShowString(48, 24, (char *)(g_lang_cn ? "保存" : "Save"), OLED_8X16);
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 画语言切换子界面
 */
static void LSetup_DrawLang(void)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(0, 16, (char *)"按确认键切换英文", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"OK to switch EN", OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 16, (char *)"按确认键切换中文", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"OK to switch CN", OLED_8X16);
    }
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 速度转字符串 "50Hz"
 */
static void LSpeedToStr(u8 v)
{
    u8 i = 0;

    if (v >= 100)
    {
        g_spd_str[i++] = '1';
        v %= 100;
        g_spd_str[i++] = (char)('0' + v / 10);
        v %= 10;
    }
    else if (v >= 10)
    {
        g_spd_str[i++] = (char)('0' + v / 10);
        v %= 10;
    }
    g_spd_str[i++] = (char)('0' + v);

    if (g_edit_unit)
    {
        g_spd_str[i++] = 'c';
        g_spd_str[i++] = 'm';
    }
    else
    {
        g_spd_str[i++] = 'H';
        g_spd_str[i++] = 'z';
    }
    g_spd_str[i] = 0;
}

/**
 * @brief 字符串转 40x16 位图
 */
static void LTextToBmp(const char *str, u8 inv)
{
    u8 col, p, i, c;

    for (col = 0; col < 5; col++)
    {
        c = (u8)str[col];
        if (c == 0 || c < ' ' || c > '~') c = ' ';
        for (p = 0; p < 2; p++)
            for (i = 0; i < 8; i++)
                g_txt_bmp[p * 40 + col * 8 + i] = inv ?
                    (u8)~OLED_F8x16[c - ' '][i + p * 8] :
                    OLED_F8x16[c - ' '][i + p * 8];
    }
}

/**
 * @brief 带裁剪的位图绘制
 */
static void LDrawTextClip(u8 x, int16 yy, u8 w, u8 h)
{
    int16 ty;
    u8    i, j;

    for (j = 0; j < h; j++)
    {
        ty = yy + j;
        if (ty < 0 || ty > 63)
            continue;
        for (i = 0; i < w; i++)
        {
            if (g_txt_bmp[(j >> 3) * w + i] & (1 << (j & 7)))
                OLED_DrawPoint(x + i, (u8)ty);
        }
    }
}

/**
 * @brief 速度静态界面
 */
static void LSpeed_Draw(void)
{
    int8  r;
    int16 yy;
    u8    idx;

    OLED_ClearArea(40, 8, 48, 56);

    for (r = -1; r <= 1; r++)
    {
        if ((int16)g_spd_index + r < 0 || (int16)g_spd_index + r > g_edit_tbl_max)
            continue;
        idx = (u8)(g_spd_index + r);
        yy  = 24 + r * 16;
        LSpeedToStr(g_edit_tbl[idx]);
        LTextToBmp(g_spd_str, (r == 0) ? 1 : 0);
        LDrawTextClip(44, yy, 40, 16);
    }
    OLED_UpdateArea(40, 8, 48, 56);
}

/**
 * @brief 速度滚动动画帧
 */
static void LSpeed_DrawRoll(void)
{
    int16 yy;
    u8    idx;

    OLED_ClearArea(40, 8, 48, 56);

    LSpeedToStr(g_edit_tbl[g_spd_target]);
    LTextToBmp(g_spd_str, 1);
    LDrawTextClip(44, 24, 40, 16);

    yy = 24 - (int16)g_spd_off * g_spd_dir;
    if (yy + 16 > 8 && yy < 56)
    {
        LSpeedToStr(g_edit_tbl[g_spd_index]);
        LTextToBmp(g_spd_str, 0);
        LDrawTextClip(44, yy, 40, 16);
    }

    idx = g_spd_target;
    yy  = 24 + (int16)(16 - g_spd_off) * g_spd_dir;
    if (yy + 16 > 8 && yy < 56)
    {
        LSpeedToStr(g_edit_tbl[idx]);
        LTextToBmp(g_spd_str, 0);
        LDrawTextClip(44, yy, 40, 16);
    }

    OLED_UpdateArea(40, 8, 48, 56);
}

/**
 * @brief 启动滚动
 */
static void LSpeed_RollTo(int8 dir)
{
    int8 t;

    if (g_spd_act)
    {
        g_spd_pending = dir;
        return;
    }
    t = (int8)(g_spd_index + dir);
    if (t < 0 || t > g_edit_tbl_max)
        return;
    g_spd_dir    = dir;
    g_spd_target = (u8)t;
    g_spd_off    = 0;
    g_spd_act    = 1;
}

/**
 * @brief 滚动动画心跳
 */
static void LSpeed_RollTick(void)
{
    g_spd_off = (u8)(g_spd_off + 4);

    if (g_spd_off >= 16)
    {
        int8 pd;

        g_spd_off   = 0;
        g_spd_index = g_spd_target;
        g_spd_act   = 0;
        LSpeed_Draw();
        if (g_spd_pending)
        {
            pd = g_spd_pending;
            g_spd_pending = 0;
            LSpeed_RollTo(pd);
        }
        return;
    }
    LSpeed_DrawRoll();
}

/**
 * @brief 速度滚轮初始化
 */
static void LSpeed_WheelInit(void)
{
    u16 val = 0;
    u8  i;

    g_edit_tbl     = g_tbl_speed;
    g_edit_tbl_max = LSETUP_SPEED_MAX_INDEX;
    g_edit_unit    = 0;

    if (g_lsetup_index == 1)
    {
        g_pend_limit_run_spd = g_limit_run_spd;
        val = g_pend_limit_run_spd;
    }
    else if (g_lsetup_index == 5)
    {
        g_pend_limit_slow_up_spd = g_limit_slow_up_spd;
        val = g_pend_limit_slow_up_spd;
    }
    else
    {
        g_pend_limit_slow_dn_spd = g_limit_slow_dn_spd;
        val = g_pend_limit_slow_dn_spd;
    }

    g_spd_index = 0;
    for (i = 0; i <= g_edit_tbl_max; i++)
    {
        if (g_edit_tbl[i] <= val)
            g_spd_index = i;
    }
    g_spd_target  = g_spd_index;
    g_spd_off     = 0;
    g_spd_act     = 0;
    g_spd_dir     = 1;
    g_spd_pending = 0;
}

/**
 * @brief 门高编辑初始化
 */
static void LHeight_Init(void)
{
    g_pend_limit_door_height_cm = g_limit_door_height_cm;
    g_height_val = g_pend_limit_door_height_cm;
    if (g_height_val < LSETUP_HEIGHT_MIN)
        g_height_val = LSETUP_HEIGHT_MIN;
    if (g_height_val > LSETUP_HEIGHT_MAX)
        g_height_val = LSETUP_HEIGHT_MAX;
}

/**
 * @brief 画门高编辑界面
 */
static void LHeight_Draw(void)
{
    OLED_Clear();
    OLED_ShowString(0, 0, (char *)(g_lang_cn ? "门高:" : "DoorH:"), OLED_8X16);
    OLED_ShowNum(44, 24, g_height_val, 3, OLED_8X16);
    OLED_ShowString(68, 24, "cm", OLED_8X16);
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 门高步进
 */
static void LHeight_Step(int8 dir)
{
    u16 v = g_height_val;

    if (dir > 0)
    {
        if (v < LSETUP_HEIGHT_MAX)
            v++;
    }
    else
    {
        if (v > LSETUP_HEIGHT_MIN)
            v--;
    }

    if (v == g_height_val)
        return;

    g_height_val = v;

    OLED_ClearArea(44, 24, 40, 16);
    OLED_ShowNum(44, 24, g_height_val, 3, OLED_8X16);
    OLED_ShowString(68, 24, "cm", OLED_8X16);
    OLED_UpdateArea(44, 24, 40, 16);
}

/**
 * @brief 缓行高度编辑初始化
 */
static void LSlowCm_Init(u8 up)
{
    u16 maxv;

    g_slow_cm_up = up;
    if (up)
    {
        g_pend_limit_slow_up_cm = g_limit_slow_up_cm;
        g_slow_cm_val = g_pend_limit_slow_up_cm;
    }
    else
    {
        g_pend_limit_slow_dn_cm = g_limit_slow_dn_cm;
        g_slow_cm_val = g_pend_limit_slow_dn_cm;
    }

    maxv = (g_pend_limit_door_height_cm > 0) ? g_pend_limit_door_height_cm : 999u;
    if (g_slow_cm_val > maxv)
        g_slow_cm_val = maxv;
}

/**
 * @brief 画缓行高度编辑界面
 */
static void LSlowCm_Draw(void)
{
    OLED_Clear();
    OLED_ShowString(0, 0, (char *)(g_slow_cm_up ? (g_lang_cn ? "上缓行:" : "UpSlow:") : (g_lang_cn ? "下缓行:" : "DnSlow:")), OLED_8X16);
    OLED_ShowNum(44, 24, g_slow_cm_val, 3, OLED_8X16);
    OLED_ShowString(68, 24, "cm", OLED_8X16);
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 缓行高度步进（0 ~ 门高）
 */
static void LSlowCm_Step(int8 dir)
{
    u16 v = g_slow_cm_val;
    u16 maxv = (g_pend_limit_door_height_cm > 0) ? g_pend_limit_door_height_cm : 999u;

    if (dir > 0)
    {
        if (v < maxv)
            v++;
    }
    else
    {
        if (v > 0)
            v--;
    }

    if (v == g_slow_cm_val)
        return;

    g_slow_cm_val = v;

    OLED_ClearArea(44, 24, 40, 16);
    OLED_ShowNum(44, 24, g_slow_cm_val, 3, OLED_8X16);
    OLED_ShowString(68, 24, "cm", OLED_8X16);
    OLED_UpdateArea(44, 24, 40, 16);
}

/**
 * @brief 把当前编辑值写回参数并保存
 */
static void LSetup_CommitValue(void)
{
    if (g_edit_type == LSETUP_EDIT_HEIGHT)
    {
        g_pend_limit_door_height_cm = g_height_val;
    }
    else if (g_edit_type == LSETUP_EDIT_SPEED)
    {
        u8 val = g_edit_tbl[g_spd_index];

        if (g_lsetup_index == 1)
            g_pend_limit_run_spd = val;
        else if (g_lsetup_index == 5)
            g_pend_limit_slow_up_spd = val;
        else
            g_pend_limit_slow_dn_spd = val;
    }
    else if (g_edit_type == LSETUP_EDIT_SLOW_CM)
    {
        if (g_slow_cm_up)
            g_pend_limit_slow_up_cm = g_slow_cm_val;
        else
            g_pend_limit_slow_dn_cm = g_slow_cm_val;
    }
}

/**
 * @brief 由缓行高度(cm)和门高换算缓行比例
 * @note  上缓行=离底部高度；下缓行=离底部高度，换算成从顶部算的比例
 */
static void LSetup_RefreshSlowRatios(void)
{
    u16 h = g_limit_door_height_cm;

    if (h == 0)
    {
        g_limit_slow_up_ratio = 0;
        g_limit_slow_dn_ratio = 0;
        return;
    }

    if (g_limit_slow_up_cm >= h)
        g_limit_slow_up_ratio = 0;
    else
        g_limit_slow_up_ratio = (u16)(1000u - (u32)g_limit_slow_up_cm * 1000u / h);

    if (g_limit_slow_dn_cm >= h)
        g_limit_slow_dn_ratio = 0;
    else
        g_limit_slow_dn_ratio = (u16)(1000u - (u32)g_limit_slow_dn_cm * 1000u / h);
}

/**
 * @brief 长按确认时把待保存限位参数写回正在使用的参数
 */
static void LSetup_CommitPending(void)
{
    g_limit_door_height_cm = g_pend_limit_door_height_cm;
    g_limit_run_spd        = g_pend_limit_run_spd;
    g_limit_slow_up_spd    = g_pend_limit_slow_up_spd;
    g_limit_slow_dn_spd    = g_pend_limit_slow_dn_spd;
    g_limit_slow_up_cm     = g_pend_limit_slow_up_cm;
    g_limit_slow_dn_cm     = g_pend_limit_slow_dn_cm;
    LSetup_RefreshSlowRatios();
}

/**
 * @brief 进入编辑
 */
static void LSetup_EnterEdit(void)
{
    g_edit_type = g_lsetup_menu[g_lsetup_index].type;
    g_lsetup_mode = 1;

    if (g_edit_type == LSETUP_EDIT_HEIGHT)
    {
        LHeight_Init();
        LHeight_Draw();
    }
    else if (g_edit_type == LSETUP_EDIT_SPEED)
    {
        LSpeed_WheelInit();
        OLED_Clear();
        OLED_UpdateArea(0, 0, 128, 64);
        LSpeed_Draw();
    }
    else if (g_edit_type == LSETUP_EDIT_SLOW_CM)
    {
        LSlowCm_Init(g_lsetup_index == 3);
        LSlowCm_Draw();
    }
}

/**
 * @brief 进入限位设置界面
 */
void LSetup_Entry(void)
{
    if (g_lsetup_keep_index == 1)   /* 只有显式置 1 才保留（xdata 上电是垃圾值） */
        g_lsetup_keep_index = 0;
    else
        g_lsetup_index = 0;

    g_lsetup_mode  = 0;
    g_lsetup_lang  = 0;
    g_lsetup_reset = 0;
    g_lsetup_save_show = 0;
    g_lsetup_save_tick = 0;

    g_pend_limit_door_height_cm = g_limit_door_height_cm;
    g_pend_limit_run_spd        = g_limit_run_spd;
    g_pend_limit_slow_up_spd    = g_limit_slow_up_spd;
    g_pend_limit_slow_dn_spd    = g_limit_slow_dn_spd;
    g_pend_limit_slow_up_cm     = g_limit_slow_up_cm;
    g_pend_limit_slow_dn_cm     = g_limit_slow_dn_cm;

    LSetup_DrawMenu();
}

/**
 * @brief 从记忆/配对返回 Setup 时保留当前菜单位置
 */
void LSetup_KeepIndex(void)
{
    g_lsetup_keep_index = 1;
}

/**
 * @brief 画恢复出厂确认界面
 */
static void LSetup_DrawReset(void)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(0, 16, (char *)"确认恢复出厂", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"长按确认执行", OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 16, (char *)"Factory reset?", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"Hold OK / Back", OLED_8X16);
    }
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 执行恢复出厂：清参数区和遥控配对区，然后软件复位
 */
static void LSetup_ResetFactory(void)
{
    Eeprom_EraseSector(EEPROM_ADDR_PARAM);   /* 电机参数扇区 1 */
    RcPair_Clear();                          /* 遥控配对扇区 0 */
    Eeprom_SoftReset();                      /* 重启进首次模式选择 */
}

/**
 * @brief 设置界面心跳：保存提示倒计时 + 速度滚轮动画
 */
void LSetup_Tick(void)
{
    if (g_lsetup_save_show)
    {
        if (++g_lsetup_save_tick >= 125)
        {
            g_lsetup_save_show = 0;
            g_lsetup_save_tick = 0;
            LSetup_DrawMenu();
        }
        return;
    }

    if (g_lsetup_mode == 1 &&
        g_edit_type == LSETUP_EDIT_SPEED &&
        g_spd_act)
    {
        LSpeed_RollTick();
    }
}

/**
 * @brief 上键
 */
LSM_State_t LSetup_OnKeyUp(void)
{
    if (g_lsetup_lang || g_lsetup_reset)
        return LSM_STATE_SETUP;

    if (g_lsetup_mode == 1)
    {
        if (g_edit_type == LSETUP_EDIT_SPEED)
            LSpeed_RollTo(1);
        return LSM_STATE_SETUP;
    }

    g_lsetup_index = (g_lsetup_index == 0) ? (u8)(LSETUP_ITEM_SIZE - 1) : (u8)(g_lsetup_index - 1);
    LSetup_DrawMenu();
    return LSM_STATE_SETUP;
}

/**
 * @brief 下键
 */
LSM_State_t LSetup_OnKeyDown(void)
{
    if (g_lsetup_lang || g_lsetup_reset)
        return LSM_STATE_SETUP;

    if (g_lsetup_mode == 1)
    {
        if (g_edit_type == LSETUP_EDIT_SPEED)
            LSpeed_RollTo(-1);
        return LSM_STATE_SETUP;
    }

    g_lsetup_index = (u8)((g_lsetup_index + 1) % LSETUP_ITEM_SIZE);
    LSetup_DrawMenu();
    return LSM_STATE_SETUP;
}

/**
 * @brief 上键长按：门高加 1
 */
LSM_State_t LSetup_OnKeyUpLong(void)
{
    if (g_lsetup_lang || g_lsetup_reset)
        return LSM_STATE_SETUP;

    if (g_lsetup_mode == 1 && g_edit_type == LSETUP_EDIT_HEIGHT)
        LHeight_Step(1);
    else if (g_lsetup_mode == 1 && g_edit_type == LSETUP_EDIT_SLOW_CM)
        LSlowCm_Step(1);

    return LSM_STATE_SETUP;
}

/**
 * @brief 下键长按：门高减 1
 */
LSM_State_t LSetup_OnKeyDownLong(void)
{
    if (g_lsetup_lang || g_lsetup_reset)
        return LSM_STATE_SETUP;

    if (g_lsetup_mode == 1 && g_edit_type == LSETUP_EDIT_HEIGHT)
        LHeight_Step(-1);
    else if (g_lsetup_mode == 1 && g_edit_type == LSETUP_EDIT_SLOW_CM)
        LSlowCm_Step(-1);

    return LSM_STATE_SETUP;
}

/**
 * @brief 上键按下沿：编辑门高/缓行高度时立即加 1（和编码器一致）
 */
LSM_State_t LSetup_OnKeyUpPress(void)
{
    if (g_lsetup_lang || g_lsetup_reset || g_lsetup_mode != 1)
        return LSM_STATE_SETUP;

    if (g_edit_type == LSETUP_EDIT_HEIGHT)
        LHeight_Step(1);
    else if (g_edit_type == LSETUP_EDIT_SLOW_CM)
        LSlowCm_Step(1);

    return LSM_STATE_SETUP;
}

/**
 * @brief 下键按下沿：编辑门高/缓行高度时立即减 1（和编码器一致）
 */
LSM_State_t LSetup_OnKeyDownPress(void)
{
    if (g_lsetup_lang || g_lsetup_reset || g_lsetup_mode != 1)
        return LSM_STATE_SETUP;

    if (g_edit_type == LSETUP_EDIT_HEIGHT)
        LHeight_Step(-1);
    else if (g_edit_type == LSETUP_EDIT_SLOW_CM)
        LSlowCm_Step(-1);

    return LSM_STATE_SETUP;
}

/**
 * @brief 确认键
 */
LSM_State_t LSetup_OnConfirm(void)
{
    u8 item = g_lsetup_index;

    if (g_lsetup_reset)
        return LSM_STATE_SETUP;   /* 短按无效，防误触 */

    if (g_lsetup_lang)
    {
        g_lang_cn = !g_lang_cn;
        LSetup_DrawLang();
        return LSM_STATE_SETUP;
    }

    if (g_lsetup_mode == 1)
        return LSM_STATE_SETUP;   /* 编辑中确认不动作，和编码器一致 */

    if (item == 2)   /* 行程标定 */
        return LSM_STATE_MEMORY;

    if (item == 7)   /* 遥控配对 */
        return LSM_STATE_LEARN;

    if (item == 8)   /* 语言切换 */
    {
        g_lsetup_lang = 1;
        LSetup_DrawLang();
        return LSM_STATE_SETUP;
    }

    if (item == 9)   /* 恢复出厂 */
    {
        g_lsetup_reset = 1;
        LSetup_DrawReset();
        return LSM_STATE_SETUP;
    }

    if (g_lsetup_menu[item].type == LSETUP_EDIT_NONE)
        return LSM_STATE_SETUP;

    LSetup_EnterEdit();
    return LSM_STATE_SETUP;
}

/**
 * @brief 长按确认：保存全部限位参数
 */
LSM_State_t LSetup_OnConfirmLong(void)
{
    if (g_lsetup_reset)
    {
        LSetup_ResetFactory();
        return LSM_STATE_SETUP;   /* 实际不会返回 */
    }

    if (g_lsetup_lang || g_lsetup_mode == 1)
        return LSM_STATE_SETUP;

    LSetup_CommitPending();
    Param_Save();
    g_lsetup_save_show = 1;
    g_lsetup_save_tick = 0;
    LSetup_DrawSave();
    return LSM_STATE_SETUP;
}

/**
 * @brief 返回键
 */
LSM_State_t LSetup_OnBack(void)
{
    if (g_lsetup_reset)
    {
        g_lsetup_reset = 0;
        LSetup_DrawMenu();
        return LSM_STATE_SETUP;
    }

    if (g_lsetup_lang)
    {
        g_lsetup_lang = 0;
        LSetup_DrawMenu();
        return LSM_STATE_SETUP;
    }

    if (g_lsetup_mode == 1)
    {
        LSetup_CommitValue();
        g_lsetup_mode = 0;
        LSetup_DrawMenu();
        return LSM_STATE_SETUP;
    }
    return LSM_STATE_WORK;
}

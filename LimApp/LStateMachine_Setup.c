#include "LStateMachine_Setup.h"
#include "LStateMachine_Learn.h"
#include "LStateMachine_Memory.h"
#include "LStateMachine_Jog.h"
#include "OLED.h"
#include "Param.h"
#include "Eeprom.h"
#include "RcPair.h"
#include "Interlock.h"

extern u8 g_lang_cn;

#define LSETUP_ITEM_SIZE  13
#define LSETUP_PAGE_SIZE  3
#define LSETUP_ROW_H      16
#define LSETUP_LIST_Y     16

#define LSETUP_EDIT_NONE    0
#define LSETUP_EDIT_HEIGHT  1
#define LSETUP_EDIT_SPEED   2
#define LSETUP_EDIT_DIST     3
#define LSETUP_EDIT_TURN    4

/* 菜单索引：新增项目时只改这里和菜单表 */
#define LSETUP_ITEM_JOG          2
#define LSETUP_ITEM_RUN_SPD      3
#define LSETUP_ITEM_TRAVEL       4
#define LSETUP_ITEM_UP_SLOW_CM   5
#define LSETUP_ITEM_DN_SLOW_CM   6
#define LSETUP_ITEM_UP_SLOW_SPD  7
#define LSETUP_ITEM_DN_SLOW_SPD  8
#define LSETUP_ITEM_REMOTE       9
#define LSETUP_ITEM_LANG         10
#define LSETUP_ITEM_INTERLOCK    11
#define LSETUP_ITEM_RESET        12

#define LSETUP_HEIGHT_MIN   50
#define LSETUP_HEIGHT_MAX   999
#define LSETUP_SPEED_MAX_INDEX 8
#define LSETUP_DIST_MAX_INDEX  11

typedef struct {
    const char *name_cn;
    const char *name_en;
    u8  type;
} LSetupItem_t;

static const LSetupItem_t code g_lsetup_menu[] = {
    {"门高",         "DoorH",      LSETUP_EDIT_HEIGHT},
    {"切换电机转向", "Turn Switch", LSETUP_EDIT_TURN},
    {"电机点动",     "Jog Motor",  LSETUP_EDIT_NONE},
    {"整体运行速度", "RunSpd",     LSETUP_EDIT_SPEED},
    {"行程标定",     "TravelCal",  LSETUP_EDIT_NONE},
    {"上缓行距离",   "UpSlowDist", LSETUP_EDIT_DIST},
    {"下缓行距离",   "DnSlowDist", LSETUP_EDIT_DIST},
    {"上缓行速度",   "UpSlowSpd",  LSETUP_EDIT_SPEED},
    {"下缓行速度",   "DnSlowSpd",  LSETUP_EDIT_SPEED},
    {"遥控配对",     "RemotePair", LSETUP_EDIT_NONE},
    {"语言切换",     "Language",   LSETUP_EDIT_NONE},
    {"互锁设置",     "Interlock",  LSETUP_EDIT_NONE},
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
static u8  g_lsetup_exit;         /* 1=未保存退出确认界面 */

/* 待保存限位参数：长按确认前不参与 Work/Running */
static u16 g_pend_limit_door_height_cm;
static u8  g_pend_limit_run_spd;
static u8  g_pend_limit_slow_up_spd;
static u8  g_pend_limit_slow_dn_spd;
static u16 g_pend_limit_slow_up_cm;
static u16 g_pend_limit_slow_dn_cm;
static u32 g_pend_limit_slow_up_total_ms;
static u32 g_pend_limit_slow_dn_total_ms;
static u8  g_pend_limit_slow_up_freq;
static u8  g_pend_limit_slow_dn_freq;
static u8  g_pend_travel_up_set;
static u8  g_pend_travel_dn_set;
static u8  g_pend_motor_rev;
static u8  g_lsetup_turn;
static u8  g_lsetup_interlock;
static u8  g_pend_interlock_enabled;

/* ---- 滚轮编辑状态（速度/距离） ---- */
static const u8 code g_tbl_speed[] = {20,30,40,50,60,70,80,90,100};
static const u8 code g_tbl_dist[]  = {20,25,30,35,40,45,50,60,70,80,90,100};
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


static const char *LSetup_ItemName(u8 idx)
{
    return g_lang_cn ? g_lsetup_menu[idx].name_cn : g_lsetup_menu[idx].name_en;
}

/**
 * @brief 画 Setup 菜单
 */
/**
 * @brief 计算 OLED 文本宽度：中文 16px，ASCII 8px。
 */
static u8 LSetup_TextWidth(const char *str)
{
    u8 w = 0;
    u8 c;

    while (*str)
    {
        c = (u8)*str;
        if (c >= 0xA1)
        {
            w += 16;
            str += 2;
        }
        else
        {
            w += 8;
            str++;
        }
    }
    return w;
}

static void LSetup_DrawMenu(void)
{
    u8 i, idx, y, w, x;

    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, GearIcon);
    OLED_ShowString(96, 0, (char *)(g_lang_cn ? "设置" : "Setup"), OLED_8X16);

    for (i = 0; i < LSETUP_PAGE_SIZE; i++)
    {
        idx = (g_lsetup_index / LSETUP_PAGE_SIZE) * LSETUP_PAGE_SIZE + i;
        if (idx >= LSETUP_ITEM_SIZE)
            break;
        y = LSETUP_LIST_Y + i * LSETUP_ROW_H;
        w = LSetup_TextWidth((char *)LSetup_ItemName(idx));
        x = (w >= 128) ? 0 : (u8)((128 - w) / 2);
        OLED_ShowString(x, y, (char *)LSetup_ItemName(idx), OLED_8X16);
    }

    y = (u8)(LSETUP_LIST_Y + (g_lsetup_index % LSETUP_PAGE_SIZE) * LSETUP_ROW_H);
    OLED_ReverseArea(0, y, 128, LSETUP_ROW_H);
    OLED_Update();
}

/**
 * @brief 画保存提示
 */
static void LSetup_DrawSave(void)
{
    OLED_Clear();
    OLED_ShowString(48, 24, (char *)(g_lang_cn ? "保存" : "Save"), OLED_8X16);
    OLED_Update();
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
    OLED_Update();
}

/**
 * @brief 数值转字符串 "50Hz" / "30cm"
 */
static void LSetup_DrawTurn(void)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(16, 0, (char *)"切换电机转向", OLED_8X16);
        OLED_ShowString(48, 16, (char *)(g_pend_motor_rev ? "逆转" : "顺转"), OLED_8X16);
        OLED_ShowString(28, 32, (char *)"上键:顺转", OLED_8X16);
        OLED_ShowString(28, 48, (char *)"下键:逆转", OLED_8X16);
    }
    else
    {
        OLED_ShowString(20, 0, (char *)"Turn Switch", OLED_8X16);
        OLED_ShowString(52, 16, (char *)(g_pend_motor_rev ? "REV" : "FWD"), OLED_8X16);
        OLED_ShowString(40, 32, (char *)"Up:FWD", OLED_8X16);
        OLED_ShowString(40, 48, (char *)"Dn:REV", OLED_8X16);
    }
    OLED_Update();
}

static void LSetup_DrawInterlock(void)
{
    const char *status;
    const char *on_text;
    const char *off_text;
    u8 w, x;

    OLED_Clear();
    if (g_lang_cn)
    {
        status   = g_pend_interlock_enabled ? "互锁状态:开启" : "互锁状态:关闭";
        on_text  = "开启互锁";
        off_text = "关闭互锁";
    }
    else
    {
        status   = g_pend_interlock_enabled ? "Interlock:ON" : "Interlock:OFF";
        on_text  = "Interlock ON";
        off_text = "Interlock OFF";
    }

    w = LSetup_TextWidth(status);
    x = (w >= 128) ? 0 : (u8)((128 - w) / 2);
    OLED_ShowString(x, 0, (char *)status, OLED_8X16);

    w = LSetup_TextWidth(on_text);
    x = (w >= 128) ? 0 : (u8)((128 - w) / 2);
    OLED_ShowString(x, 16, (char *)on_text, OLED_8X16);

    w = LSetup_TextWidth(off_text);
    x = (w >= 128) ? 0 : (u8)((128 - w) / 2);
    OLED_ShowString(x, 32, (char *)off_text, OLED_8X16);

    OLED_ReverseArea(0, g_pend_interlock_enabled ? 16 : 32, 128, LSETUP_ROW_H);
    OLED_Update();
}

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
 * @brief 滚轮静态界面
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
 * @brief 滚轮滚动动画帧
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
 * @brief 滚轮编辑初始化
 */
static void LSpeed_WheelInit(void)
{
    u16 val = 0;
    u16 maxv;
    u8  i;

    if (g_lsetup_index == LSETUP_ITEM_UP_SLOW_CM ||
        g_lsetup_index == LSETUP_ITEM_DN_SLOW_CM)
    {
        g_edit_tbl     = g_tbl_dist;
        g_edit_tbl_max = LSETUP_DIST_MAX_INDEX;
        g_edit_unit    = 1;

        if (g_lsetup_index == LSETUP_ITEM_UP_SLOW_CM)
        {
            g_pend_limit_slow_up_cm = g_limit_slow_up_cm;
            val = g_pend_limit_slow_up_cm;
        }
        else
        {
            g_pend_limit_slow_dn_cm = g_limit_slow_dn_cm;
            val = g_pend_limit_slow_dn_cm;
        }

        maxv = (g_pend_limit_door_height_cm > 0) ? g_pend_limit_door_height_cm : 999u;
        while (g_edit_tbl_max > 0 && g_edit_tbl[g_edit_tbl_max] > maxv)
            g_edit_tbl_max--;
    }
    else
    {
        g_edit_tbl     = g_tbl_speed;
        g_edit_tbl_max = LSETUP_SPEED_MAX_INDEX;
        g_edit_unit    = 0;

        if (g_lsetup_index == LSETUP_ITEM_RUN_SPD)
        {
            g_pend_limit_run_spd = g_limit_run_spd;
            val = g_pend_limit_run_spd;
        }
        else if (g_lsetup_index == LSETUP_ITEM_UP_SLOW_SPD)
        {
            g_pend_limit_slow_up_spd = g_limit_slow_up_spd;
            val = g_pend_limit_slow_up_spd;
        }
        else
        {
            g_pend_limit_slow_dn_spd = g_limit_slow_dn_spd;
            val = g_pend_limit_slow_dn_spd;
        }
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
    OLED_Update();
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

        if (g_lsetup_index == LSETUP_ITEM_RUN_SPD)
            g_pend_limit_run_spd = val;
        else if (g_lsetup_index == LSETUP_ITEM_UP_SLOW_SPD)
            g_pend_limit_slow_up_spd = val;
        else
            g_pend_limit_slow_dn_spd = val;
    }
    else if (g_edit_type == LSETUP_EDIT_DIST)
    {
        u8 val = g_edit_tbl[g_spd_index];

        if (g_lsetup_index == LSETUP_ITEM_UP_SLOW_CM)
            g_pend_limit_slow_up_cm = val;
        else
            g_pend_limit_slow_dn_cm = val;
    }
}

/**
 * @brief 由缓行距离(cm)和门高换算缓行比例
 * @note  上缓行=离底部距离；下缓行=离底部距离，换算成从顶部算的比例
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
    u8 dir_changed = (g_pend_motor_rev != g_motor_rev) ? 1 : 0;

    Interlock_SetEnabled(g_pend_interlock_enabled);
    Param_SetMotorDir(g_pend_motor_rev);
    g_limit_door_height_cm = g_pend_limit_door_height_cm;
    g_limit_run_spd        = g_pend_limit_run_spd;
    g_limit_slow_up_spd    = g_pend_limit_slow_up_spd;
    g_limit_slow_dn_spd    = g_pend_limit_slow_dn_spd;
    g_limit_slow_up_cm     = g_pend_limit_slow_up_cm;
    g_limit_slow_dn_cm     = g_pend_limit_slow_dn_cm;
    g_pend_motor_rev       = g_motor_rev;

    if (dir_changed)
    {
        g_pend_travel_up_set = 0;
        g_pend_travel_dn_set = 0;
    }
    else
    {
        if (g_pend_travel_up_set)
        {
            g_limit_slow_up_total_ms = g_pend_limit_slow_up_total_ms;
            g_limit_slow_up_freq     = g_pend_limit_slow_up_freq;
            g_pend_travel_up_set = 0;
        }
        if (g_pend_travel_dn_set)
        {
            g_limit_slow_dn_total_ms = g_pend_limit_slow_dn_total_ms;
            g_limit_slow_dn_freq     = g_pend_limit_slow_dn_freq;
            g_pend_travel_dn_set = 0;
        }
    }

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
    else if (g_edit_type == LSETUP_EDIT_SPEED ||
             g_edit_type == LSETUP_EDIT_DIST)
    {
        LSpeed_WheelInit();
        OLED_Clear();
        OLED_Update();
        LSpeed_Draw();
    }
}

/**
 * @brief 进入限位设置界面
 */
void LSetup_Entry(void)
{
    u8 keep_pending = 0;

    if (g_lsetup_keep_index == 1)   /* 只有显式置 1 才保留（xdata 上电是垃圾值） */
    {
        keep_pending = 1;
        g_lsetup_keep_index = 0;
    }
    else
        g_lsetup_index = 0;

    g_lsetup_mode  = 0;
    g_lsetup_lang  = 0;
    g_lsetup_reset = 0;
    g_lsetup_exit = 0;
    g_lsetup_turn = 0;
    g_lsetup_interlock = 0;
    g_lsetup_save_show = 0;
    g_lsetup_save_tick = 0;

    if (!keep_pending)
    {
        g_pend_limit_door_height_cm = g_limit_door_height_cm;
        g_pend_limit_run_spd        = g_limit_run_spd;
        g_pend_limit_slow_up_spd    = g_limit_slow_up_spd;
        g_pend_limit_slow_dn_spd    = g_limit_slow_dn_spd;
        g_pend_limit_slow_up_cm     = g_limit_slow_up_cm;
        g_pend_limit_slow_dn_cm     = g_limit_slow_dn_cm;
        g_pend_limit_slow_up_total_ms = g_limit_slow_up_total_ms;
        g_pend_limit_slow_dn_total_ms = g_limit_slow_dn_total_ms;
        g_pend_limit_slow_up_freq = g_limit_slow_up_freq;
        g_pend_limit_slow_dn_freq = g_limit_slow_dn_freq;
        g_pend_travel_up_set = 0;
        g_pend_travel_dn_set = 0;
        g_pend_motor_rev            = g_motor_rev;
        g_pend_interlock_enabled    = Interlock_GetEnabled();
    }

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
 * @brief 记录本次行程标定结果，等待设置菜单长按保存
 * @param up 1=上行程 0=下行程
 * @param total_ms 该方向全程运行时间
 * @param freq 标定时的频率
 */
void LSetup_SetTravelCalibration(u8 up, u32 total_ms, u8 freq)
{
    if (up)
    {
        g_pend_limit_slow_up_total_ms = total_ms;
        g_pend_limit_slow_up_freq = freq;
        g_pend_travel_up_set = 1;
    }
    else
    {
        g_pend_limit_slow_dn_total_ms = total_ms;
        g_pend_limit_slow_dn_freq = freq;
        g_pend_travel_dn_set = 1;
    }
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
    OLED_Update();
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

static u8 LSetup_HasPending(void)
{
    if (g_pend_travel_up_set || g_pend_travel_dn_set) return 1;
    if (g_pend_limit_door_height_cm != g_limit_door_height_cm) return 1;
    if (g_pend_motor_rev != g_motor_rev) return 1;
    if (g_pend_interlock_enabled != Interlock_GetEnabled()) return 1;
    if (g_pend_limit_run_spd != g_limit_run_spd) return 1;
    if (g_pend_limit_slow_up_spd != g_limit_slow_up_spd) return 1;
    if (g_pend_limit_slow_dn_spd != g_limit_slow_dn_spd) return 1;
    if (g_pend_limit_slow_up_cm != g_limit_slow_up_cm) return 1;
    if (g_pend_limit_slow_dn_cm != g_limit_slow_dn_cm) return 1;
    return 0;
}

static void LSetup_DrawExitPrompt(void)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(0, 16, (char *)"有修改未保存", OLED_8X16);
        OLED_ShowString(0, 32, (char *)"长按确认保存", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"返回键直接退出", OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 16, (char *)"Unsaved changes", OLED_8X16);
        OLED_ShowString(0, 32, (char *)"Hold OK to save", OLED_8X16);
        OLED_ShowString(0, 48, (char *)"Back: discard", OLED_8X16);
    }
    OLED_Update();
}
/**
 * @brief 设置界面心跳：保存提示倒计时 + 滚轮动画
 */
void LSetup_Tick(void)
{
    if (g_lsetup_turn || g_lsetup_exit || g_lsetup_interlock)
        return;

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
        (g_edit_type == LSETUP_EDIT_SPEED || g_edit_type == LSETUP_EDIT_DIST) &&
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
    if (g_lsetup_interlock)
    {
        g_pend_interlock_enabled = 1;
        LSetup_DrawInterlock();
        return LSM_STATE_SETUP;
    }

    if (g_lsetup_turn)
    {
        g_pend_motor_rev = 0;
        LSetup_DrawTurn();
        return LSM_STATE_SETUP;
    }

    if (g_lsetup_lang || g_lsetup_reset || g_lsetup_exit || g_lsetup_turn ||
        g_lsetup_interlock)
        return LSM_STATE_SETUP;

    if (g_lsetup_mode == 1)
    {
        if (g_edit_type == LSETUP_EDIT_SPEED || g_edit_type == LSETUP_EDIT_DIST)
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
    if (g_lsetup_interlock)
    {
        g_pend_interlock_enabled = 0;
        LSetup_DrawInterlock();
        return LSM_STATE_SETUP;
    }

    if (g_lsetup_turn)
    {
        g_pend_motor_rev = 1;
        LSetup_DrawTurn();
        return LSM_STATE_SETUP;
    }

    if (g_lsetup_lang || g_lsetup_reset || g_lsetup_exit || g_lsetup_turn ||
        g_lsetup_interlock)
        return LSM_STATE_SETUP;

    if (g_lsetup_mode == 1)
    {
        if (g_edit_type == LSETUP_EDIT_SPEED || g_edit_type == LSETUP_EDIT_DIST)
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
    if (g_lsetup_lang || g_lsetup_reset || g_lsetup_exit || g_lsetup_turn ||
        g_lsetup_interlock)
        return LSM_STATE_SETUP;

    if (g_lsetup_mode == 1 && g_edit_type == LSETUP_EDIT_HEIGHT)
        LHeight_Step(1);

    return LSM_STATE_SETUP;
}

/**
 * @brief 下键长按：门高减 1
 */
LSM_State_t LSetup_OnKeyDownLong(void)
{
    if (g_lsetup_lang || g_lsetup_reset || g_lsetup_exit || g_lsetup_turn ||
        g_lsetup_interlock)
        return LSM_STATE_SETUP;

    if (g_lsetup_mode == 1 && g_edit_type == LSETUP_EDIT_HEIGHT)
        LHeight_Step(-1);

    return LSM_STATE_SETUP;
}

/**
 * @brief 上键按下沿：编辑门高时立即加 1（和编码器一致）
 */
LSM_State_t LSetup_OnKeyUpPress(void)
{
    if (g_lsetup_lang || g_lsetup_reset || g_lsetup_exit || g_lsetup_turn ||
        g_lsetup_interlock || g_lsetup_mode != 1)
        return LSM_STATE_SETUP;

    if (g_edit_type == LSETUP_EDIT_HEIGHT)
        LHeight_Step(1);

    return LSM_STATE_SETUP;
}

/**
 * @brief 下键按下沿：编辑门高时立即减 1（和编码器一致）
 */
LSM_State_t LSetup_OnKeyDownPress(void)
{
    if (g_lsetup_lang || g_lsetup_reset || g_lsetup_exit || g_lsetup_turn ||
        g_lsetup_interlock || g_lsetup_mode != 1)
        return LSM_STATE_SETUP;

    if (g_edit_type == LSETUP_EDIT_HEIGHT)
        LHeight_Step(-1);

    return LSM_STATE_SETUP;
}

/**
 * @brief 确认键
 */
LSM_State_t LSetup_OnConfirm(void)
{
    u8 item = g_lsetup_index;

    if (g_lsetup_interlock)
    {
        LSetup_DrawInterlock();
        return LSM_STATE_SETUP;
    }

    if (g_lsetup_reset)
        return LSM_STATE_SETUP;   /* 短按无效，防误触 */

    if (g_lsetup_turn)
        return LSM_STATE_SETUP;

    if (g_lsetup_exit)
        return LSM_STATE_SETUP;

    if (g_lsetup_lang)
    {
        g_lang_cn = !g_lang_cn;
        LSetup_DrawLang();
        return LSM_STATE_SETUP;
    }

    if (g_lsetup_mode == 1)
        return LSM_STATE_SETUP;   /* 编辑中确认不动作，和编码器一致 */

    if (item == 1)   /* turn */
    {
        g_lsetup_turn = 1;
        LSetup_DrawTurn();
        return LSM_STATE_SETUP;
    }

    if (item == LSETUP_ITEM_JOG)
        return LSM_STATE_JOG;

    if (item == LSETUP_ITEM_TRAVEL)
        return LSM_STATE_MEMORY;

    if (item == LSETUP_ITEM_REMOTE)
        return LSM_STATE_LEARN;

    if (item == LSETUP_ITEM_LANG)
    {
        g_lsetup_lang = 1;
        LSetup_DrawLang();
        return LSM_STATE_SETUP;
    }

    if (item == LSETUP_ITEM_INTERLOCK)
    {
        g_lsetup_interlock = 1;
        LSetup_DrawInterlock();
        return LSM_STATE_SETUP;
    }

    if (item == LSETUP_ITEM_RESET)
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
    if (g_lsetup_interlock)
        g_lsetup_interlock = 0;

    if (g_lsetup_reset)
    {
        LSetup_ResetFactory();
        return LSM_STATE_SETUP;   /* 实际不会返回 */
    }

    if (g_lsetup_exit)
    {
        LSetup_CommitPending();
        Param_Save();
        g_lsetup_exit = 0;
        g_lsetup_mode = 0;
        return LSM_STATE_WORK;
    }

    if (g_lsetup_lang || g_lsetup_turn || g_lsetup_exit || g_lsetup_mode == 1)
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
    if (g_lsetup_exit)
    {
        g_lsetup_exit = 0;
        g_lsetup_mode = 0;
        return LSM_STATE_WORK;
    }

    if (g_lsetup_turn)
    {
        g_lsetup_turn = 0;
        LSetup_DrawMenu();
        return LSM_STATE_SETUP;
    }

    if (g_lsetup_interlock)
    {
        g_lsetup_interlock = 0;
        LSetup_DrawMenu();
        return LSM_STATE_SETUP;
    }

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

    if (LSetup_HasPending())
    {
        g_lsetup_exit = 1;
        LSetup_DrawExitPrompt();
        return LSM_STATE_SETUP;
    }

    return LSM_STATE_WORK;
}

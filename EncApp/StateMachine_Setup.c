#include "StateMachine_Setup.h"
#include "OLED.h"
#include "Key.h"
#include "Motor.h"
#include "Param.h"
#include "SysTick.h"
#include "Eeprom.h"
#include "RcPair.h"
#include "Wtn6170.h"
#include "Interlock.h"

/* ---- 菜单项类型 ---- */
#define SETUP_ITEM_NUM    0
#define SETUP_ITEM_LANG   1
#define SETUP_ITEM_LEARN  2
#define SETUP_ITEM_RESET 3
#define SETUP_ITEM_TURN  4
#define SETUP_ITEM_JOG   5
#define SETUP_ITEM_LIMIT 6
#define SETUP_ITEM_INTERLOCK 7

/* ---- 编辑子界面类型 ---- */
#define SETUP_EDIT_NONE   0    /* 暂未实现 */
#define SETUP_EDIT_SPEED  2    /* 速度：档位滚动选择 */
#define SETUP_EDIT_DIST   3    /* 距离：档位滚动选择 */
#define SETUP_EDIT_HEIGHT 4    /* 门高：连续数值编辑 (cm) */

/* ---- 菜单项 ---- */
typedef struct {
    const char *name_cn;
    const char *name_en;
    u8  type;
    u8  edit;
} SetupItem_t;

static const SetupItem_t code g_setup_menu[] = {
    {"门高",         "DoorH",        SETUP_ITEM_NUM, SETUP_EDIT_HEIGHT},
    {"切换电机转向", "Turn Switch", SETUP_ITEM_TURN, SETUP_EDIT_NONE},
    {"电机点动",     "Jog Motor",    SETUP_ITEM_JOG, SETUP_EDIT_NONE},
    {"整体运行速度", "RunSpeed",     SETUP_ITEM_NUM, SETUP_EDIT_SPEED},
    {"上下限位设置", "Set Limits",   SETUP_ITEM_LIMIT, SETUP_EDIT_NONE},
    {"上缓行速度",   "UpSlowSpd",    SETUP_ITEM_NUM, SETUP_EDIT_SPEED},
    {"下缓行速度",   "DnSlowSpd",    SETUP_ITEM_NUM, SETUP_EDIT_SPEED},
    {"上缓行距离",   "UpSlowDist",   SETUP_ITEM_NUM, SETUP_EDIT_DIST},
    {"下缓行距离",   "DnSlowDist",   SETUP_ITEM_NUM, SETUP_EDIT_DIST},
    {"遥控配对",     "RemotePair",   SETUP_ITEM_LEARN, SETUP_EDIT_NONE},
    {"语言切换",     "Language",     SETUP_ITEM_LANG, SETUP_EDIT_NONE},
    {"互锁设置",     "Interlock",    SETUP_ITEM_INTERLOCK, SETUP_EDIT_NONE},
    {"恢复出厂",     "Reset",        SETUP_ITEM_RESET, SETUP_EDIT_NONE},
};


/* 菜单索引：速度/距离编辑依赖这些索引 */
#define SETUP_IDX_RUN_SPEED      3
#define SETUP_IDX_UP_SLOW_SPD    5
#define SETUP_IDX_DN_SLOW_SPD    6
#define SETUP_IDX_UP_SLOW_DIST   7
#define SETUP_IDX_DN_SLOW_DIST   8
#define SETUP_MENU_SIZE   (sizeof(g_setup_menu) / sizeof(g_setup_menu[0]))
#define SETUP_PAGE_SIZE   3                /* 每页 3 项 */
#define SETUP_ROW_H       16               /* 8x16 行高 */
#define SETUP_LIST_Y      16               /* 列表起始 Y（标题占 16px） */
#define SETUP_HL_STEP     4                /* 每帧滑 4px，一行 4 帧滑完 */
#define SETUP_BAR_X       125              /* 右侧滑块 X */
#define SETUP_BAR_W       3                /* 左侧滑块宽度 */
#define SETUP_JOG_READ_MS 100  /* 点动页当前角度刷新间隔 */

/* ---- 编辑子界面 ---- */
#define SETUP_JOG_FREQ_HZ 50.0f
#define SETUP_MODE_MENU  0
#define SETUP_MODE_EDIT  1
#define SETUP_MODE_LANG  2
#define SETUP_MODE_RESET 3
#define SETUP_MODE_EXIT  4
#define SETUP_MODE_TURN  5
#define SETUP_MODE_JOG   6
#define SETUP_MODE_LIMIT 7
#define SETUP_MODE_INTERLOCK 8
#define SETUP_SAVE_TICKS 125    /* "保存"停留约 1s（125 x 8ms） */

/* ---- 当前状态 ---- */
static u8 g_menu_index = 0;   /* 当前选中项 */
static u8 g_sess_up_set  = 0; /* 本次进 Setup 是否重新设过上限位角度 */
static u8 g_sess_dn_set  = 0; /* 本次进 Setup 是否重新设过下限位角度 */
static u8 g_lang_snap    = 1; /* 进入 Setup 时的语言快照 */
u8 g_lang_cn    = 1;   /* 1=中文 0=英文，由 Param_Load 从 EEPROM 恢复 */
static u8 g_hl_y       = SETUP_LIST_Y;     /* 高亮条当前 Y */
static u8 g_hl_target  = SETUP_LIST_Y;     /* 高亮条目标 Y */
static u8 g_hl_active  = 0;                /* 动画进行中 */

/* ---- 编辑状态 ---- */
static u8 g_setup_mode  = SETUP_MODE_MENU;   /* 菜单/编辑 */
static u8 g_edit_item   = 0;                 /* 正在编辑的菜单项 */
static u8 g_save_show   = 0;                 /* 显示"保存"中 */
static u8 g_save_tick   = 0;
static u16 g_angle_read_tick = 0;  /* 点动页角度读发起节流时刻 */
static float g_edit_real;        /* 点动页最近一次真实角度（异步读缓存） */
static u8    g_edit_valid;       /* 1=缓存有效 */

static u8    g_setup_jog_dir;  /* 0=停止 1=上行点动 2=下行点动 */

/* ---- 待保存参数：长按确认前不参与 Work/Running ---- */
static float g_pend_lim_up = DEFAULT_LIM_UP;
static float g_pend_lim_dn = DEFAULT_LIM_DN;
static u8    g_pend_slow_up_spd  = DEFAULT_SLOW_SPD;
static u8    g_pend_slow_dn_spd  = DEFAULT_SLOW_SPD;
static u8    g_pend_slow_up_dist = DEFAULT_SLOW_DIST;
static u8    g_pend_slow_dn_dist = DEFAULT_SLOW_DIST;
static u8    g_pend_run_spd      = DEFAULT_RUN_SPD;
static u8    g_pend_motor_rev;
static u8    g_pend_interlock_enabled;
static u16   g_pend_door_height_cm = DEFAULT_DOOR_HEIGHT_CM;
static u16   g_edit_angle_shown; /* 上次上屏的当前角度(0.1度)，变了才刷 */

/* ---- 方向选择框状态 ---- */
#define ARROW_UP_X    32               /* 上行三角 X（左） */
#define ARROW_DN_X    80               /* 下行三角 X（右） */
#define ARROW_Y       40               /* 三角 Y（第三四行区域居中） */
#define FRAME_SIZE    20               /* 方框边长（三角 16px + 每边 2px） */
#define FRAME_LEFT    30               /* 框住上行时的 X */
#define FRAME_RIGHT   78               /* 框住下行时的 X */
#define FRAME_Y       38               /* 框 Y */
#define FRAME_STEP    12                /* 每帧滑动 8px（改这个可调速） */

static u8 g_frame_x   = FRAME_LEFT;    /* 框当前 X */
static u8 g_frame_tg  = FRAME_LEFT;    /* 框目标 X */
static u8 g_frame_act = 0;             /* 滑动动画中 */
static u8 g_frame_oldx = FRAME_LEFT;    /* 上一帧框位置（局部擦除用） */
/* ---- 滚轮编辑状态（速度 Hz / 距离 cm 共用同一套滚轮 UI） ---- */
static const u8 code g_tbl_speed[] = {20,30,40,50,60,70,80,90,100};                /* 速度 (Hz) */
static const u8 code g_tbl_dist[]  = {20,25,30,35,40,45,50,60,70,80,90,100}; /* 缓行距离 (cm) */
#define SPD_MAX_INDEX   8
#define DIST_MAX_INDEX  11
static const u8 code *g_edit_tbl;   /* 当前滚轮表（显式 code 指针，进入编辑时重赋） */
static u8   g_edit_tbl_max;    /* 当前表末索引 */
static u8   g_edit_unit;       /* 0=Hz 1=cm（字符串后缀） */
static u8   g_spd_index  = 4;    /* 当前档位 */
static u8   g_spd_target = 4;    /* 滚动目标档位 */
static u8   g_spd_off    = 0;    /* 滚动偏移 0~12 */
static u8   g_spd_act    = 0;    /* 滚动动画中 */
static int8 g_spd_pending = 0;   /* 滚动中收到的新方向：当前档滚完继续滚（快速连按不丢键） */
static int8 g_spd_dir   = 1;    /* 滚动方向：+1 上滚(档位+) -1 下滚(档位-) */
static char g_spd_str[6];        /* 数值字符串 "50Hz"/"30cm" */
static u8 xdata g_txt_bmp[80];   /* 40 列 x 2 页位图缓冲（最多 5 字符 8X16） */

/* ---- 门高编辑状态（1cm 步进） ---- */
#define DOOR_HEIGHT_MIN   50
#define DOOR_HEIGHT_MAX   999
static u16 g_height_val;          /* 当前编辑值 (cm) */

static const char *Setup_ItemName(u8 idx)
{
    return g_lang_cn ? g_setup_menu[idx].name_cn : g_setup_menu[idx].name_en;
}


static u8 Setup_TextWidth(const char *str)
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
/* 画当前页列表（3 项），高亮行反色 */
static void Setup_DrawList(void)
{
    u8 i, idx, y, w, x;

    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, GearIcon);
    OLED_ShowString(96, 0, (char *)(g_lang_cn ? "设置" : "Setup"), OLED_8X16);

    for (i = 0; i < SETUP_PAGE_SIZE; i++)
    {
        idx = (g_menu_index / SETUP_PAGE_SIZE) * SETUP_PAGE_SIZE + i;
        if (idx >= SETUP_MENU_SIZE)
            break;
        y = SETUP_LIST_Y + i * SETUP_ROW_H;
        w = Setup_TextWidth(Setup_ItemName(idx));
        x = (w >= 128) ? 0 : (u8)((128 - w) / 2);
        OLED_ShowString(x, y, (char *)Setup_ItemName(idx), OLED_8X16);
    }

    g_hl_y      = (u8)(SETUP_LIST_Y + (g_menu_index % SETUP_PAGE_SIZE) * SETUP_ROW_H);
    g_hl_target = g_hl_y;
    g_hl_active = 0;
    OLED_ReverseArea(0, g_hl_y, 128, SETUP_ROW_H);   /* 反色 = 选中 */
    OLED_DrawRect(SETUP_BAR_X, g_hl_y, SETUP_BAR_W, SETUP_ROW_H, OLED_FILLED);  /* 右侧滑块 */
    OLED_Update();   /* full refresh, include title row */
}

/* 进入 Setup */
void Setup_Init(void)
{
    g_setup_mode = SETUP_MODE_MENU;
    g_menu_index = 0;
    g_lang_snap  = g_lang_cn;
    g_hl_active  = 0;    /* no animation */
    /* xdata 静态变量上电是垃圾值（大模式），这里显式清零 */
    g_edit_real        = 0.0f;
    g_edit_valid       = 0;
    g_edit_angle_shown = 0xFFFF;
    g_pend_lim_up = g_lim_up;
    g_pend_lim_dn = g_lim_dn;
    g_pend_slow_up_spd  = g_slow_up_spd;
    g_pend_slow_dn_spd  = g_slow_dn_spd;
    g_pend_slow_up_dist = g_slow_up_dist;
    g_pend_slow_dn_dist = g_slow_dn_dist;
    g_pend_run_spd      = g_run_spd;
    g_pend_motor_rev    = g_motor_rev;
    g_pend_interlock_enabled = Interlock_GetEnabled();
    g_pend_door_height_cm = g_door_height_cm;

    g_setup_jog_dir  = 0;
    g_sess_up_set = 0;
    g_sess_dn_set = 0;
    g_save_show        = 0;
    g_save_tick        = 0;
	  g_height_val = DEFAULT_DOOR_HEIGHT_CM;
    Setup_DrawList();
}

/* 整页重画（换页/切语言时） */
void Setup_ShowMenu(void)
{
    Setup_DrawList();
}

/* 画语言切换子界面：双语言提示，按确认后才切换 */
static void Setup_DrawLang(void)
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
 * @brief 画恢复出厂确认界面
 */
static void Setup_DrawReset(void)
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
static void Setup_ResetFactory(void)
{
    Eeprom_EraseSector(EEPROM_ADDR_PARAM);   /* 电机参数扇区 1 */
    RcPair_Clear();                          /* 遥控配对扇区 0 */
    Eeprom_SoftReset();                      /* 重启进首次模式选择 */
}

/* 移动选中：同页用滑动动画，跨页直接重画 */
static void Setup_MoveTo(u8 idx)
{
    u8 old_page, new_page;
    u8 old_y, new_y, top;

    if (g_hl_active)   /* 动画还没走完，这次按键直接丢弃 */
        return;

    old_page = g_menu_index / SETUP_PAGE_SIZE;
    new_page = idx / SETUP_PAGE_SIZE;

    if (old_page != new_page)
    {
        g_menu_index = idx;
        Setup_DrawList();                    /* 跨页：整页重画，高亮直接定位 */
        return;
    }

    old_y = (u8)(SETUP_LIST_Y + (g_menu_index % SETUP_PAGE_SIZE) * SETUP_ROW_H);
    g_menu_index = idx;
    new_y = (u8)(SETUP_LIST_Y + (idx % SETUP_PAGE_SIZE) * SETUP_ROW_H);

    /* 选中行反色立即切换，左侧滑块再平滑滑过去 */
    OLED_ReverseArea(0, old_y, 128, SETUP_ROW_H);
    OLED_ReverseArea(0, new_y, 128, SETUP_ROW_H);
    top = (old_y < new_y) ? old_y : new_y;
    OLED_UpdateArea(0, top, 128,
                    (u8)(((old_y > new_y ? old_y : new_y) - top) + SETUP_ROW_H));

    g_hl_target = new_y;
    g_hl_active = 1;                         /* 同页：启动滑块滑动 */
}

/* ---- 速度转字符串："100Hz" 等 ---- */
static void SpeedToStr(u8 v)
{
    u8 i = 0;

    if (v >= 100)
    {
        g_spd_str[i++] = '1';                      /* 百位 */
        v %= 100;
        g_spd_str[i++] = (char)('0' + v / 10);     /* 十位（100 时为 0，不能省） */
        v %= 10;
    }
    else if (v >= 10)
    {
        g_spd_str[i++] = (char)('0' + v / 10);     /* 十位 */
        v %= 10;
    }
    g_spd_str[i++] = (char)('0' + v);              /* 个位 */
    if (g_edit_unit)                               /* 距离 cm / 速度 Hz */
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

/* ---- 把字符串按 8X16 字模展开成 40x16 位图（不足 5 字符右补空）
 *   inv=1 字模取反（黑字白底，做选中反色用） */
static void TextToBmp(const char *str, u8 inv)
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

/* ---- 带垂直裁剪的画位图：行可能部分超出屏幕，只画 0~63 内像素 ----
 *   滚动时行从屏幕边缘滑入/滑出不再"跳变割裂" */
static void DrawTextClip(u8 x, int16 yy, u8 w, u8 h)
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

/* ---- 画速度选择界面（静态）：当前档居中(y24)反色选中，上下各一档 ---- */
static void Speed_Draw(void)
{
    int8  r;
    int16 yy;
    u8    idx;

    OLED_ClearArea(40, 8, 48, 56);

    for (r = -1; r <= 1; r++)                 /* 静态 3 行 */
    {
        if ((int16)g_spd_index + r < 0 || (int16)g_spd_index + r > g_edit_tbl_max)
            continue;
        idx = (u8)(g_spd_index + r);
        yy  = 24 + r * 16;
        SpeedToStr(g_edit_tbl[idx]);
        TextToBmp(g_spd_str, (r == 0) ? 1 : 0);   /* 当前行反色=选中 */
        DrawTextClip(44, yy, 40, 16);
    }
    OLED_UpdateArea(40, 8, 48, 56);
}

/* ---- 滚动动画帧绘制：中间反色选中条固定不动，文字上下滚过它 ---- */
static void Speed_DrawRoll(void)
{
    int16 yy;
    u8    idx;

    OLED_ClearArea(40, 8, 48, 56);

    /* 1. 中间选中条固定：白底反色显示目标档位 */
    SpeedToStr(g_edit_tbl[g_spd_target]);
    TextToBmp(g_spd_str, 1);
    DrawTextClip(44, 24, 40, 16);

    /* 2. 旧当前档从中间滑出：上滚向上(y24->y8)，下滚向下(y24->y40) */
    yy = 24 - (int16)g_spd_off * g_spd_dir;
    if (yy + 16 > 8 && yy < 56)
    {
        SpeedToStr(g_edit_tbl[g_spd_index]);
        TextToBmp(g_spd_str, 0);
        DrawTextClip(44, yy, 40, 16);
    }

    /* 3. 目标档从对面滑入中间：上滚自下(y40->y24)，下滚自上(y8->y24) */
    idx = g_spd_target;
    yy  = 24 + (int16)(16 - g_spd_off) * g_spd_dir;
    if (yy + 16 > 8 && yy < 56)
    {
        SpeedToStr(g_edit_tbl[idx]);
        TextToBmp(g_spd_str, 0);
        DrawTextClip(44, yy, 40, 16);
    }

    OLED_UpdateArea(40, 8, 48, 56);
}

/* ---- 启动滚动：dir=+1 档位+1(内容上滚) dir=-1 档位-1(内容下滚) ---- */
static void Speed_RollTo(int8 dir)
{
    int8 t;

    if (g_spd_act)
    {
        g_spd_pending = dir;           /* 滚动中：记下方向，滚完继续滚（快速连按不丢键） */
        return;
    }
    t = (int8)(g_spd_index + dir);
    if (t < 0 || t > g_edit_tbl_max)
        return;                        /* 边界不动 */
    g_spd_dir   = dir;                 /* 记滚动方向：上滚/下滚 */
    g_spd_target = (u8)t;
    g_spd_off    = 0;
    g_spd_act    = 1;
}

/* ---- 滚动动画帧：8ms 一帧，每帧滚 4px，4 帧一档；反色条固定在中间 ---- */
static void Speed_RollTick(void)
{
    g_spd_off = (u8)(g_spd_off + 4);

    if (g_spd_off >= 16)
    {
        int8 pd;

        g_spd_off   = 0;
        g_spd_index = g_spd_target;
        g_spd_act   = 0;
        Speed_Draw();                 /* 完成：转静态画面 */
        if (g_spd_pending)            /* 滚动中攒下的方向：立即续滚 */
        {
            pd = g_spd_pending;
            g_spd_pending = 0;
            Speed_RollTo(pd);
        }
        return;
    }
    Speed_DrawRoll();
}

/* ---- 滚轮编辑初始化：按菜单项选表 + 读参数定位当前档位 ---- */
static void Setup_WheelInit(u8 edit)
{
    u16 val = 0;
    u8  i;

    if (edit == SETUP_EDIT_DIST)
    {
        g_edit_tbl     = g_tbl_dist;
        g_edit_tbl_max = DIST_MAX_INDEX;
        g_edit_unit    = 1;
        if (g_edit_item == SETUP_IDX_UP_SLOW_DIST)
        {
            g_pend_slow_up_dist = g_slow_up_dist;
            val = g_pend_slow_up_dist;
        }
        else
        {
            g_pend_slow_dn_dist = g_slow_dn_dist;
            val = g_pend_slow_dn_dist;
        }
    }
    else /* SETUP_EDIT_SPEED */
    {
        g_edit_tbl     = g_tbl_speed;
        g_edit_tbl_max = SPD_MAX_INDEX;
        g_edit_unit    = 0;
        if (g_edit_item == SETUP_IDX_UP_SLOW_SPD)
        {
            g_pend_slow_up_spd = g_slow_up_spd;
            val = g_pend_slow_up_spd;
        }
        else if (g_edit_item == SETUP_IDX_DN_SLOW_SPD)
        {
            g_pend_slow_dn_spd = g_slow_dn_spd;
            val = g_pend_slow_dn_spd;
        }
        else
        {
            g_pend_run_spd = g_run_spd;
            val = g_pend_run_spd;
        }
    }

    g_spd_index = 0;
    for (i = 0; i <= g_edit_tbl_max; i++)
    {
        if (g_edit_tbl[i] <= val)
            g_spd_index = i;
    }
    g_spd_target = g_spd_index;
    g_spd_off    = 0;
    g_spd_act    = 0;
    g_spd_dir    = 1;
    g_spd_pending = 0;
}

/* ---- 滚轮编辑确认：当前选中值写回对应待保存参数（上/下缓行速度、上/下缓行距离、整体速度） ---- */
static void Setup_ApplyWheel(void)
{
    u8 val = g_edit_tbl[g_spd_index];

    if (g_edit_item == SETUP_IDX_UP_SLOW_SPD)
        g_pend_slow_up_spd = val;
    else if (g_edit_item == SETUP_IDX_DN_SLOW_SPD)
        g_pend_slow_dn_spd = val;
    else if (g_edit_item == SETUP_IDX_UP_SLOW_DIST)
        g_pend_slow_up_dist = val;
    else if (g_edit_item == SETUP_IDX_DN_SLOW_DIST)
        g_pend_slow_dn_dist = val;
    else if (g_edit_item == SETUP_IDX_RUN_SPEED)
        g_pend_run_spd = val;
}

/* 进入门高编辑：从当前保存值开始 */
static void Height_Init(void)
{
    g_pend_door_height_cm = g_door_height_cm;
    g_height_val = g_pend_door_height_cm;
    if (g_height_val < DOOR_HEIGHT_MIN)
        g_height_val = DOOR_HEIGHT_MIN;
    if (g_height_val > DOOR_HEIGHT_MAX)
        g_height_val = DOOR_HEIGHT_MAX;
}

/* 画门高编辑界面 */
static void Height_Draw(void)
{
    OLED_Clear();
    OLED_ShowString(0, 0, (char *)(g_lang_cn ? "门高:" : "DoorH:"), OLED_8X16);
    OLED_ShowNum(44, 24, g_height_val, 3, OLED_8X16);
    OLED_ShowString(68, 24, "cm", OLED_8X16);
    OLED_Update();
}

/* 门高步进：上键 +1，下键 -1 */
static void Height_Step(int8 dir)
{
    u16 v = g_height_val;

    if (dir > 0)
    {
        if (v < DOOR_HEIGHT_MAX)
            v++;
    }
    else
    {
        if (v > DOOR_HEIGHT_MIN)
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

/* 门高编辑确认：写回待保存参数 */
static void Height_Apply(void)
{
    g_pend_door_height_cm = g_height_val;
}


static void Setup_ApplyEditToPending(void)
{
    if (g_setup_menu[g_edit_item].edit == SETUP_EDIT_HEIGHT)
        Height_Apply();
    else if (g_setup_menu[g_edit_item].edit == SETUP_EDIT_SPEED ||
             g_setup_menu[g_edit_item].edit == SETUP_EDIT_DIST)
        Setup_ApplyWheel();
}
static void Setup_CommitPending(void)
{
    Param_SetMotorDir(g_pend_motor_rev);
    Interlock_SetEnabled(g_pend_interlock_enabled);
    g_lim_up = g_pend_lim_up;
    g_lim_dn = g_pend_lim_dn;
    g_slow_up_spd  = g_pend_slow_up_spd;
    g_slow_dn_spd  = g_pend_slow_dn_spd;
    g_slow_up_dist = g_pend_slow_up_dist;
    g_slow_dn_dist = g_pend_slow_dn_dist;
    g_run_spd      = g_pend_run_spd;
    g_door_height_cm = g_pend_door_height_cm;
    Param_NormalizeLimits();

    if (g_sess_up_set)
        g_enc_lim_up_set = 1;
    if (g_sess_dn_set)
        g_enc_lim_dn_set = 1;
    g_pend_motor_rev = g_motor_rev;
}
/**
 * @brief Edit sub-page heartbeat for height and wheel values.
 */
static void Setup_EditTick(void)
{
    if (g_setup_menu[g_edit_item].edit == SETUP_EDIT_HEIGHT)
        return;

    if (g_spd_act)
        Speed_RollTick();
}
static void Setup_SubTick(void)
{
    float raw;
    u8 x0, w;

    if (g_setup_mode == SETUP_MODE_JOG)
        Motor_FreqJogPoll();

    if (g_frame_act)
    {
        g_frame_oldx = g_frame_x;
        if (g_frame_x < g_frame_tg)
        {
            g_frame_x = (u8)(g_frame_x + FRAME_STEP);
            if (g_frame_x >= g_frame_tg)
            {
                g_frame_x = g_frame_tg;
                g_frame_act = 0;
            }
        }
        else if (g_frame_x > g_frame_tg)
        {
            g_frame_x = (u8)(g_frame_x - FRAME_STEP);
            if (g_frame_x <= g_frame_tg)
            {
                g_frame_x = g_frame_tg;
                g_frame_act = 0;
            }
        }
        else
            g_frame_act = 0;

        x0 = (g_frame_oldx < g_frame_x) ? g_frame_oldx : g_frame_x;
        w  = (u8)(((g_frame_oldx > g_frame_x ? g_frame_oldx : g_frame_x) - x0 + FRAME_SIZE));

        OLED_ClearArea(x0, FRAME_Y, w, FRAME_SIZE);
        OLED_ShowImage(ARROW_UP_X, ARROW_Y, 16, 16, SetupArrowUpIcon);
        OLED_ShowImageFlipY(ARROW_DN_X, ARROW_Y, 16, 16, SetupArrowUpIcon);
        OLED_DrawRect(g_frame_x, FRAME_Y, FRAME_SIZE, FRAME_SIZE, OLED_UNFILLED);
        OLED_UpdateArea(x0, FRAME_Y, w, FRAME_SIZE);
    }

    if (g_setup_mode != SETUP_MODE_JOG)
        return;

    if (Motor_AsyncPollPos(&raw))
    {
        g_edit_real  = raw;
        g_edit_valid = 1;
        SM_UpdateEncoderLimitOutput(raw);
    }

    if (g_edit_valid)
    {
        u16 v = (u16)(Param_AngleView(g_edit_real) * 10.0f + 0.5f);
        if (v != g_edit_angle_shown)
        {
            g_edit_angle_shown = v;
            OLED_ShowFloatNum(72, 0, Param_AngleView(g_edit_real), 3, 1, OLED_8X16);
            OLED_UpdateArea(72, 0, 48, 16);
        }
    }

    if (!Motor_AsyncBusy() &&
        (u16)(SysTick_GetTick() - g_angle_read_tick) >= SETUP_JOG_READ_MS)
    {
        g_angle_read_tick = SysTick_GetTick();
        Motor_AsyncReadPos();
    }
}
/**
 * @brief 动画帧，主循环约每 8ms 调用一次
 *
 * 编辑界面刷新、菜单保存提示倒计时、菜单高亮动画都在这里推进。
 */
void Setup_AnimTick(void)
{
    u8 y_old, y_new, y_top, y_bot, h;

    if (SM_GetState() != STATE_SETUP)
        return;

    if (g_setup_mode == SETUP_MODE_JOG || g_setup_mode == SETUP_MODE_LIMIT)
    {
        Setup_SubTick();
        return;
    }

    if (g_setup_mode == SETUP_MODE_EDIT)
    {
        Setup_EditTick();
        return;
    }

    if (g_setup_mode == SETUP_MODE_LANG || g_setup_mode == SETUP_MODE_RESET ||
        g_setup_mode == SETUP_MODE_EXIT || g_setup_mode == SETUP_MODE_TURN ||
        g_setup_mode == SETUP_MODE_JOG || g_setup_mode == SETUP_MODE_LIMIT ||
        g_setup_mode == SETUP_MODE_INTERLOCK)
        return;

    if (g_save_show)
    {
        if (++g_save_tick >= SETUP_SAVE_TICKS)
        {
            g_save_show = 0;
            Setup_ShowMenu();
        }
        return;
    }

    if (!g_hl_active || g_hl_y == g_hl_target)
    {
        g_hl_active = 0;
        return;
    }

    y_old = g_hl_y;
    if (g_hl_y < g_hl_target)
        g_hl_y = (u8)(g_hl_y + SETUP_HL_STEP);
    else
        g_hl_y = (u8)(g_hl_y - SETUP_HL_STEP);
    y_new = g_hl_y;

    /* 只移动右侧窄滑块，不反色文字行，避免半个汉字被切花 */
    OLED_ClearArea(SETUP_BAR_X, y_old, SETUP_BAR_W, SETUP_ROW_H);
    OLED_DrawRect(SETUP_BAR_X, y_new, SETUP_BAR_W, SETUP_ROW_H, OLED_FILLED);

    y_top = (y_old < y_new) ? y_old : y_new;
    y_bot = (y_old > y_new) ? y_old : y_new;
    h     = (u8)(y_bot - y_top + SETUP_ROW_H);
    OLED_UpdateArea(SETUP_BAR_X, y_top, SETUP_BAR_W, h);
}

static void Setup_DrawTurn(void)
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

static void Setup_DrawInterlock(void)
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

    w = Setup_TextWidth(status);
    x = (w >= 128) ? 0 : (u8)((128 - w) / 2);
    OLED_ShowString(x, 0, (char *)status, OLED_8X16);

    w = Setup_TextWidth(on_text);
    x = (w >= 128) ? 0 : (u8)((128 - w) / 2);
    OLED_ShowString(x, 16, (char *)on_text, OLED_8X16);

    w = Setup_TextWidth(off_text);
    x = (w >= 128) ? 0 : (u8)((128 - w) / 2);
    OLED_ShowString(x, 32, (char *)off_text, OLED_8X16);

    OLED_ReverseArea(0, g_pend_interlock_enabled ? 16 : 32, 128, SETUP_ROW_H);
    OLED_Update();
}

static void Setup_DrawArrows(void)
{
    OLED_ShowImage(ARROW_UP_X, ARROW_Y, 16, 16, SetupArrowUpIcon);
    OLED_ShowImageFlipY(ARROW_DN_X, ARROW_Y, 16, 16, SetupArrowUpIcon);
    OLED_DrawRect(g_frame_x, FRAME_Y, FRAME_SIZE, FRAME_SIZE, OLED_UNFILLED);
}

static void Setup_DrawJog(void)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(0, 0, (char *)"当前角度:", OLED_8X16);
        OLED_ShowFloatNum(72, 0, 0.0f, 3, 1, OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 0, (char *)"CurAngle:", OLED_8X16);
        OLED_ShowFloatNum(72, 0, 0.0f, 3, 1, OLED_8X16);
    }
    Setup_DrawArrows();
    OLED_Update();
    g_edit_angle_shown = 0xFFFF;
    g_angle_read_tick = (u16)(SysTick_GetTick() - SETUP_JOG_READ_MS);
}

static void Setup_DrawLimitSet(void)
{
    OLED_Clear();

    OLED_ShowString(0, 0, (char *)(g_lang_cn ? "上" : "U"), OLED_8X16);
    OLED_ShowString(0, 16, (char *)(g_lang_cn ? "下" : "D"), OLED_8X16);

    if (g_lang_cn)
    {
        OLED_ShowString(16, 0, (char *)((g_sess_up_set || g_enc_lim_up_set) ? "限位已记录" : "键:当前记上限"), OLED_8X16);
        OLED_ShowString(16, 16, (char *)((g_sess_dn_set || g_enc_lim_dn_set) ? "限位已记录" : "键:当前记下限"), OLED_8X16);
    }
    else
    {
        OLED_ShowString(16, 0, (char *)((g_sess_up_set || g_enc_lim_up_set) ? "KEY: SET" : "KEY: SAVE"), OLED_8X16);
        OLED_ShowString(16, 16, (char *)((g_sess_dn_set || g_enc_lim_dn_set) ? "KEY: SET" : "KEY: SAVE"), OLED_8X16);
    }

    Setup_DrawArrows();
    OLED_Update();
}

static void Setup_RecordLimit(u8 up)
{
    float raw;

    if (!Motor_GetPosition(&raw))
        return;

    g_edit_real = raw;
    g_edit_valid = 1;

    if (up)
    {
        g_pend_lim_up = raw;
        g_sess_up_set = 1;
    }
    else
    {
        g_pend_lim_dn = raw;
        g_sess_dn_set = 1;
    }

    Setup_DrawLimitSet();
}
AppState_t Setup_OnKeyUp(void)
{
    u8 idx;
    if (g_setup_mode == SETUP_MODE_INTERLOCK)
    {
        g_pend_interlock_enabled = 1;
        Setup_DrawInterlock();
        return STATE_SETUP;
    }

    if (g_setup_mode == SETUP_MODE_TURN)
    {
        g_pend_motor_rev = 0;
        Setup_DrawTurn();
        return STATE_SETUP;
    }


    if (g_setup_mode == SETUP_MODE_LANG || g_setup_mode == SETUP_MODE_RESET ||
        g_setup_mode == SETUP_MODE_EXIT || g_setup_mode == SETUP_MODE_TURN ||
        g_setup_mode == SETUP_MODE_JOG || g_setup_mode == SETUP_MODE_LIMIT ||
        g_setup_mode == SETUP_MODE_INTERLOCK)
        return STATE_SETUP;

    if (g_setup_mode == SETUP_MODE_EDIT)
    {
        if (g_setup_menu[g_edit_item].edit == SETUP_EDIT_SPEED ||
            g_setup_menu[g_edit_item].edit == SETUP_EDIT_DIST)
            Speed_RollTo(1);

        return STATE_SETUP;
    }

    idx = (g_menu_index == 0) ? (u8)(SETUP_MENU_SIZE - 1) : (u8)(g_menu_index - 1);
    Setup_MoveTo(idx);
    return STATE_SETUP;
}

AppState_t Setup_OnKeyDown(void)
{
    u8 idx;
    if (g_setup_mode == SETUP_MODE_INTERLOCK)
    {
        g_pend_interlock_enabled = 0;
        Setup_DrawInterlock();
        return STATE_SETUP;
    }

    if (g_setup_mode == SETUP_MODE_TURN)
    {
        g_pend_motor_rev = 1;
        Setup_DrawTurn();
        return STATE_SETUP;
    }


    if (g_setup_mode == SETUP_MODE_LANG || g_setup_mode == SETUP_MODE_RESET ||
        g_setup_mode == SETUP_MODE_EXIT || g_setup_mode == SETUP_MODE_TURN ||
        g_setup_mode == SETUP_MODE_JOG || g_setup_mode == SETUP_MODE_LIMIT ||
        g_setup_mode == SETUP_MODE_INTERLOCK)
        return STATE_SETUP;

    if (g_setup_mode == SETUP_MODE_EDIT)
    {
        if (g_setup_menu[g_edit_item].edit == SETUP_EDIT_SPEED ||
            g_setup_menu[g_edit_item].edit == SETUP_EDIT_DIST)
            Speed_RollTo(-1);

        return STATE_SETUP;
    }

    idx = (u8)((g_menu_index + 1) % SETUP_MENU_SIZE);
    Setup_MoveTo(idx);
    return STATE_SETUP;
}

/* 上键长按/按住重复：门高编辑时加 1 */
AppState_t Setup_OnKeyUpLong(void)
{
    if (g_setup_mode == SETUP_MODE_RESET || g_setup_mode == SETUP_MODE_EXIT ||
        g_setup_mode == SETUP_MODE_TURN || g_setup_mode == SETUP_MODE_INTERLOCK)
        return STATE_SETUP;

    if (g_setup_mode == SETUP_MODE_EDIT &&
        g_setup_menu[g_edit_item].edit == SETUP_EDIT_HEIGHT)
        Height_Step(1);

    return STATE_SETUP;
}

/* 下键长按/按住重复：门高编辑时减 1 */
AppState_t Setup_OnKeyDownLong(void)
{
    if (g_setup_mode == SETUP_MODE_RESET || g_setup_mode == SETUP_MODE_EXIT ||
        g_setup_mode == SETUP_MODE_TURN || g_setup_mode == SETUP_MODE_INTERLOCK)
        return STATE_SETUP;

    if (g_setup_mode == SETUP_MODE_EDIT &&
        g_setup_menu[g_edit_item].edit == SETUP_EDIT_HEIGHT)
        Height_Step(-1);

    return STATE_SETUP;
}

/* 确认键：菜单模式进入选项；编辑模式忽略 */
AppState_t Setup_OnConfirm(void)
{
    const SetupItem_t *item;

    if (g_setup_mode == SETUP_MODE_INTERLOCK)
    {
        Setup_DrawInterlock();
        return STATE_SETUP;
    }

    if (g_save_show)   /* 保存提示期间忽略确认键，防止遥控释放补发的短按误进选项 */
        return STATE_SETUP;

    if (g_setup_mode == SETUP_MODE_EDIT)
        return STATE_SETUP;

    if (g_setup_mode == SETUP_MODE_RESET || g_setup_mode == SETUP_MODE_EXIT ||
        g_setup_mode == SETUP_MODE_TURN)
        return STATE_SETUP;   /* 短按无效，防误触 */

    if (g_setup_mode == SETUP_MODE_LANG)
    {
        g_lang_cn = !g_lang_cn;
        Setup_DrawLang();
        return STATE_SETUP;
    }

    item = &g_setup_menu[g_menu_index];

    if (item->type == SETUP_ITEM_LEARN)
        return STATE_LEARN;

    if (item->type == SETUP_ITEM_LANG)
    {
        g_setup_mode = SETUP_MODE_LANG;
        Setup_DrawLang();
        return STATE_SETUP;
    }

    if (item->type == SETUP_ITEM_RESET)
    {
        g_setup_mode = SETUP_MODE_RESET;
        Setup_DrawReset();
        return STATE_SETUP;
    }

    if (item->type == SETUP_ITEM_TURN)
    {
        g_setup_mode = SETUP_MODE_TURN;
        Setup_DrawTurn();
        return STATE_SETUP;
    }

    if (item->type == SETUP_ITEM_INTERLOCK)
    {
        g_setup_mode = SETUP_MODE_INTERLOCK;
        Setup_DrawInterlock();
        return STATE_SETUP;
    }

    if (item->type == SETUP_ITEM_JOG)
    {
        Motor_FreqJogCancel();
        g_setup_jog_dir = 0;
        g_setup_mode  = SETUP_MODE_JOG;
        g_frame_x     = FRAME_LEFT;
        g_frame_tg    = FRAME_LEFT;
        g_frame_act   = 0;
        g_edit_valid  = 0;
        Setup_DrawJog();
        return STATE_SETUP;
    }

    if (item->type == SETUP_ITEM_LIMIT)
    {
        g_setup_mode  = SETUP_MODE_LIMIT;
        g_frame_x     = FRAME_LEFT;
        g_frame_tg    = FRAME_LEFT;
        g_frame_act   = 0;
        Setup_DrawLimitSet();
        return STATE_SETUP;
    }

    /* 数值项：门高编辑或滚轮挡位选择 */
    if (item->type == SETUP_ITEM_NUM)
    {
        g_edit_item  = g_menu_index;
        g_save_show  = 0;

        if (item->edit == SETUP_EDIT_SPEED || item->edit == SETUP_EDIT_DIST)
        {
            g_setup_mode = SETUP_MODE_EDIT;
            Setup_WheelInit(item->edit);        /* 选表 + 从参数读当前值定位档位 */
            OLED_Clear();                        /* 清显存 */
            OLED_Update();      /* 全屏推送，屏幕立即清空 */
            Speed_Draw();                       /* 静态画面（当前行反色） */
        }
        else if (item->edit == SETUP_EDIT_HEIGHT)
        {
            g_setup_mode = SETUP_MODE_EDIT;
            Height_Init();
            Height_Draw();
        }
    }
    return STATE_SETUP;
}

/**
 * @brief 本次 Setup 会话是否有未保存的修改
 * @note  角度以“点动过”为准，其它参数比较待保存值与当前值
 */
static u8 Setup_HasPending(void)
{
    if (g_pend_door_height_cm != g_door_height_cm) return 1;
    if (g_pend_motor_rev != g_motor_rev) return 1;
    if (g_pend_interlock_enabled != Interlock_GetEnabled()) return 1;
    if (g_pend_run_spd != g_run_spd) return 1;
    if (g_pend_slow_up_spd != g_slow_up_spd) return 1;
    if (g_pend_slow_dn_spd != g_slow_dn_spd) return 1;
    if (g_pend_slow_up_dist != g_slow_up_dist) return 1;
    if (g_pend_slow_dn_dist != g_slow_dn_dist) return 1;
    if (g_sess_up_set || g_sess_dn_set) return 1;   /* 本次记录过限位角 */
    if (g_lang_cn != g_lang_snap) return 1;
    return 0;
}

/**
 * @brief 画返回 Work 前的未保存提示页
 */
static void Setup_DrawExitPrompt(void)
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
 * @brief 返回键处理
 *
 * 编辑界面退出时先把修改写入待保存参数并回到 Setup 菜单，
 * 不会改动 Work/Running 正在使用的值；菜单模式下返回 Work。
 * 只有菜单长按确认才会真正写回参数并保存。
 */
AppState_t Setup_OnBack(void)
{
    if (g_setup_mode == SETUP_MODE_JOG)
    {
        g_setup_jog_dir = 0;
        g_frame_act = 0;
        Motor_FreqJogCancel();
        Motor_StopFreq();
        g_setup_mode = SETUP_MODE_MENU;
        Setup_ShowMenu();
        return STATE_SETUP;
    }

    if (g_setup_mode == SETUP_MODE_LIMIT)
    {
        g_frame_act = 0;
        g_setup_mode = SETUP_MODE_MENU;
        Setup_ShowMenu();
        return STATE_SETUP;
    }

    if (g_setup_mode == SETUP_MODE_EDIT)
    {

        Setup_ApplyEditToPending();
        g_setup_mode = SETUP_MODE_MENU;
        Setup_ShowMenu();
        return STATE_SETUP;
    }

    if (g_setup_mode == SETUP_MODE_TURN)
    {
        g_setup_mode = SETUP_MODE_MENU;
        Setup_ShowMenu();
        return STATE_SETUP;
    }

    if (g_setup_mode == SETUP_MODE_INTERLOCK)
    {
        g_setup_mode = SETUP_MODE_MENU;
        Setup_ShowMenu();
        return STATE_SETUP;
    }

    if (g_setup_mode == SETUP_MODE_RESET)
    {
        g_setup_mode = SETUP_MODE_MENU;
        Setup_ShowMenu();
        return STATE_SETUP;
    }

    if (g_setup_mode == SETUP_MODE_LANG)
    {
        g_setup_mode = SETUP_MODE_MENU;
        Setup_ShowMenu();
        return STATE_SETUP;
    }
    if (g_setup_mode == SETUP_MODE_EXIT)
    {
        g_setup_mode = SETUP_MODE_MENU;
        return STATE_WORK;   /* 放弃未保存修改 */
    }

    /* 菜单模式返回 Work：有未保存修改先弹提示 */
    if (Setup_HasPending())
    {
        g_setup_mode = SETUP_MODE_EXIT;
        Setup_DrawExitPrompt();
        return STATE_SETUP;
    }
    return STATE_WORK;
}

/* ---- 点动事件响应：按下转、松开停；方向框滑向所选方向 ---- */
AppState_t Setup_JogUp(void)
{
    if (!Param_LicenseUnlocked())
        return STATE_SETUP;

    if (g_setup_mode == SETUP_MODE_JOG)
    {
        if (!Interlock_CanOpen())
            return STATE_SETUP;
        if (g_setup_jog_dir)
            return STATE_SETUP;
        g_setup_jog_dir = 1;
        g_frame_tg  = FRAME_LEFT;
        g_frame_act = (g_frame_x != FRAME_LEFT);
        Motor_FreqJogStart(SETUP_JOG_FREQ_HZ);
        return STATE_SETUP;
    }

    if (g_setup_mode == SETUP_MODE_LIMIT)
    {
        g_frame_tg  = FRAME_LEFT;
        g_frame_act = (g_frame_x != FRAME_LEFT);
        Setup_RecordLimit(1);
        return STATE_SETUP;
    }

    if (g_setup_mode == SETUP_MODE_EDIT &&
        g_setup_menu[g_edit_item].edit == SETUP_EDIT_HEIGHT)
        Height_Step(1);

    return STATE_SETUP;
}

AppState_t Setup_JogDn(void)
{
    if (!Param_LicenseUnlocked())
        return STATE_SETUP;

    if (g_setup_mode == SETUP_MODE_JOG)
    {
        if (g_setup_jog_dir)
            return STATE_SETUP;
        g_setup_jog_dir = 2;
        g_frame_tg  = FRAME_RIGHT;
        g_frame_act = (g_frame_x != FRAME_RIGHT);
        Motor_FreqJogStart(-SETUP_JOG_FREQ_HZ);
        return STATE_SETUP;
    }

    if (g_setup_mode == SETUP_MODE_LIMIT)
    {
        g_frame_tg  = FRAME_RIGHT;
        g_frame_act = (g_frame_x != FRAME_RIGHT);
        Setup_RecordLimit(0);
        return STATE_SETUP;
    }

    if (g_setup_mode == SETUP_MODE_EDIT &&
        g_setup_menu[g_edit_item].edit == SETUP_EDIT_HEIGHT)
        Height_Step(-1);

    return STATE_SETUP;
}

AppState_t Setup_JogStop(void)
{
    if (g_setup_mode == SETUP_MODE_JOG)
    {
        g_setup_jog_dir = 0;
        Motor_FreqJogCancel();
        Motor_StopFreq();
        return STATE_SETUP;
    }

    return STATE_SETUP;
}

/**
 * @brief 从 Setup 主菜单保存全部参数
 *
 * 只有菜单模式下的长按确认才保存。先把待保存参数写回正在使用的
 * 参数，再调用一次 Param_Save() 持久化所有参数。
 */
AppState_t Setup_OnSaveLong(void)
{
    if (g_setup_mode == SETUP_MODE_INTERLOCK)
        g_setup_mode = SETUP_MODE_MENU;

    if (g_setup_mode == SETUP_MODE_RESET)
    {
        Setup_ResetFactory();
        return STATE_SETUP;   /* 实际不会返回 */
    }
    if (g_setup_mode == SETUP_MODE_EXIT)
    {
        /* 未保存提示页：长按确认保存并返回 Work */
        Setup_CommitPending();
        Param_Save();
        g_sess_up_set = 0;
        g_sess_dn_set = 0;
        g_lang_snap   = g_lang_cn;
        Wtn6170_PlayLang(VOICE_SAVE, VOICE_SAVE_EN);
        return STATE_WORK;
    }

    if (g_setup_mode != SETUP_MODE_MENU)
        return STATE_SETUP;

    //Motor_Stop();
    Setup_CommitPending();
    Param_Save();
    g_sess_up_set = 0;
    g_sess_dn_set = 0;
    g_lang_snap   = g_lang_cn;
    Wtn6170_PlayLang(VOICE_SAVE, VOICE_SAVE_EN);   /* 保存语音 */

    g_save_show = 1;
    g_save_tick = 0;
    OLED_Clear();
    OLED_ShowString(48, 24, (char *)(g_lang_cn ? "保存" : "Save"), OLED_8X16);
    OLED_Update();
    return STATE_SETUP;
}

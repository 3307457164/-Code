#include "StateMachine_Setup.h"
#include "OLED.h"

/* ---- 菜单项类型 ---- */
#define SETUP_ITEM_NUM    0
#define SETUP_ITEM_LANG   1
#define SETUP_ITEM_LEARN  2

/* ---- 菜单项 ---- */
typedef struct {
    const char *name_cn;
    const char *name_en;
    u8  type;
} SetupItem_t;

static const SetupItem_t code g_setup_menu[] = {
    {"上限位角度",   "UpperLim",     SETUP_ITEM_NUM},
    {"下限位角度",   "LowerLim",     SETUP_ITEM_NUM},
    {"上缓行速度",   "UpSlowSpd",    SETUP_ITEM_NUM},
    {"下缓行速度",   "DnSlowSpd",    SETUP_ITEM_NUM},
    {"上缓行距离",   "UpSlowDist",   SETUP_ITEM_NUM},
    {"下缓行距离",   "DnSlowDist",   SETUP_ITEM_NUM},
    {"整体运行速度", "RunSpeed",     SETUP_ITEM_NUM},
    {"语言切换",     "Language",     SETUP_ITEM_LANG},
    {"遥控学习",     "RemoteLearn",  SETUP_ITEM_LEARN},
};

#define SETUP_MENU_SIZE   (sizeof(g_setup_menu) / sizeof(g_setup_menu[0]))
#define SETUP_PAGE_SIZE   3                /* 每页 3 项 */
#define SETUP_ROW_H       16               /* 8x16 行高 */
#define SETUP_LIST_Y      16               /* 列表起始 Y（标题占 16px） */
#define SETUP_HL_STEP     4                /* 每帧滑 4px，一行 4 帧滑完 */

/* ---- 当前状态 ---- */
static u8 g_menu_index = 0;   /* 当前选中项 */
static u8 g_lang_cn    = 1;   /* 1=中文 0=英文（以后存 EEPROM） */
static u8 g_hl_y       = SETUP_LIST_Y;     /* 高亮条当前 Y */
static u8 g_hl_target  = SETUP_LIST_Y;     /* 高亮条目标 Y */
static u8 g_hl_active  = 0;                /* 动画进行中 */

static const char *Setup_ItemName(u8 idx)
{
    return g_lang_cn ? g_setup_menu[idx].name_cn : g_setup_menu[idx].name_en;
}

/* 画当前页列表（3 项），高亮行反色 */
static void Setup_DrawList(void)
{
    u8 i, idx, y;

    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, GearIcon);            /* left: gear icon */
    OLED_ShowString(96, 0, "设置", OLED_8X16);  /* right: setting */

    for (i = 0; i < SETUP_PAGE_SIZE; i++)
    {
        idx = (g_menu_index / SETUP_PAGE_SIZE) * SETUP_PAGE_SIZE + i;
        if (idx >= SETUP_MENU_SIZE)
            break;
        y = SETUP_LIST_Y + i * SETUP_ROW_H;
        OLED_ShowString(16, y, (char *)Setup_ItemName(idx), OLED_8X16);
    }

    g_hl_y      = (u8)(SETUP_LIST_Y + (g_menu_index % SETUP_PAGE_SIZE) * SETUP_ROW_H);
    g_hl_target = g_hl_y;
    OLED_ReverseArea(0, g_hl_y, 128, SETUP_ROW_H);   /* 反色 = 选中 */
    OLED_UpdateArea(0, 0, 128, 64);   /* full refresh, include title row */
}

/* 进入 Setup */
void Setup_Init(void)
{
    g_menu_index = 0;
    g_lang_cn    = 1;    /* default Chinese */
    g_hl_active  = 0;    /* no animation */
    Setup_DrawList();
}

/* 整页重画（换页/切语言时） */
void Setup_ShowMenu(void)
{
    Setup_DrawList();
}

/* 移动选中：同页用滑动动画，跨页直接重画 */
static void Setup_MoveTo(u8 idx)
{
    u8 old_page, new_page;

    old_page = g_menu_index / SETUP_PAGE_SIZE;
    new_page = idx / SETUP_PAGE_SIZE;
    g_menu_index = idx;

    if (old_page != new_page)
    {
        Setup_DrawList();                    /* 跨页：整页重画，高亮直接定位 */
        return;
    }

    g_hl_target = (u8)(SETUP_LIST_Y + (idx % SETUP_PAGE_SIZE) * SETUP_ROW_H);
    g_hl_active = 1;                         /* 同页：启动滑动 */
}

/* 动画帧：主循环每 ~8ms 调一次 */
void Setup_AnimTick(void)
{
    u8 y_old, y_new, y_top, y_bot, h;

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

    /* 旧位置取消反色 + 新位置反色，合并区域一次推送 */
    OLED_ReverseArea(0, y_old, 128, SETUP_ROW_H);
    OLED_ReverseArea(0, y_new, 128, SETUP_ROW_H);

    y_top = (y_old < y_new) ? y_old : y_new;
    y_bot = (y_old > y_new) ? y_old : y_new;
    h     = (u8)(y_bot - y_top + SETUP_ROW_H);
    OLED_UpdateArea(0, y_top, 128, h);
}

/* 上键：上一项（到头循环到底） */
AppState_t Setup_OnKeyUp(void)
{
    u8 idx = (g_menu_index == 0) ? (u8)(SETUP_MENU_SIZE - 1) : (u8)(g_menu_index - 1);
    Setup_MoveTo(idx);
    return STATE_SETUP;
}

/* 下键：下一项（到底循环回顶） */
AppState_t Setup_OnKeyDown(void)
{
    u8 idx = (u8)((g_menu_index + 1) % SETUP_MENU_SIZE);
    Setup_MoveTo(idx);
    return STATE_SETUP;
}

/* 确认键 */
AppState_t Setup_OnConfirm(void)
{
    const SetupItem_t *item = &g_setup_menu[g_menu_index];

    if (item->type == SETUP_ITEM_LEARN)
        return STATE_LEARN;

    if (item->type == SETUP_ITEM_LANG)
    {
        g_lang_cn = !g_lang_cn;
        Setup_ShowMenu();
        return STATE_SETUP;
    }

    /* 数值参数：TODO 编辑模式 */
    return STATE_SETUP;
}

AppState_t Setup_OnBack(void)
{
    return STATE_WORK;
}
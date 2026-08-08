#include "StateMachine_Setup.h"
#include "OLED.h"
#include "Key.h"
#include "Motor.h"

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
    {"遥控配对",     "RemotePair",  SETUP_ITEM_LEARN},
};

#define SETUP_MENU_SIZE   (sizeof(g_setup_menu) / sizeof(g_setup_menu[0]))
#define SETUP_PAGE_SIZE   3                /* 每页 3 项 */
#define SETUP_ROW_H       16               /* 8x16 行高 */
#define SETUP_LIST_Y      16               /* 列表起始 Y（标题占 16px） */
#define SETUP_HL_STEP     4                /* 每帧滑 4px，一行 4 帧滑完 */

/* ---- 编辑子界面 ---- */
#define SETUP_MODE_MENU  0
#define SETUP_MODE_EDIT  1
#define SETUP_SAVE_TICKS 125    /* "保存"停留约 1s（125 x 8ms） */

/* ---- 当前状态 ---- */
static u8 g_menu_index = 0;   /* 当前选中项 */
u8 g_lang_cn    = 1;   /* 1=中文 0=英文（以后存 EEPROM） */
static u8 g_hl_y       = SETUP_LIST_Y;     /* 高亮条当前 Y */
static u8 g_hl_target  = SETUP_LIST_Y;     /* 高亮条目标 Y */
static u8 g_hl_active  = 0;                /* 动画进行中 */

/* ---- 编辑状态 ---- */
static u8 g_setup_mode  = SETUP_MODE_MENU;   /* 菜单/编辑 */
static u8 g_edit_item   = 0;                 /* 正在编辑的菜单项 */
static u8 g_save_show   = 0;                 /* 显示"保存"中 */
static u8 g_save_tick   = 0;
static u8 g_ang_tick    = 0;                 /* 角度刷新节流 */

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
    OLED_ShowString(96, 0, (char *)(g_lang_cn ? "设置" : "Setup"), OLED_8X16);  /* right: setting */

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
    g_setup_mode = SETUP_MODE_MENU;
    g_menu_index = 0;
    //g_lang_cn    = 1;    /* default Chinese */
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

/* ---- 画编辑界面 ---- */
static void Setup_DrawEdit(void)
{
    float pos = 0;
    u32 ang = 0;

    Motor_GetPosition(&pos);      /* 读当前角度 */
    ang = (u32)pos;               /* 只显示整数部分 */

    OLED_Clear();
    OLED_ShowString(0, 0, (char *)(g_lang_cn ? "设置角度:" : "SetAngle:"), OLED_8X16);
    OLED_ShowNum(80, 0, ang, 3, OLED_8X16);           /* 目标角度（TODO: 存 EEPROM 后读限位值） */
    OLED_ShowString(0, 16, (char *)(g_lang_cn ? "当前角度:" : "CurAngle:"), OLED_8X16);
    OLED_ShowNum(80, 16, ang, 3, OLED_8X16);          /* 实时角度 */

    /* 第三四行：上行三角在左、下行三角在右 */
    OLED_ShowImage(ARROW_UP_X, ARROW_Y, 16, 16, SetupArrowUpIcon);
    OLED_ShowImage(ARROW_DN_X, ARROW_Y, 16, 16, SetupArrowDnIcon);

    /* 方向选择框：框住当前转动方向 */
    OLED_DrawRect(g_frame_x, FRAME_Y, FRAME_SIZE, FRAME_SIZE, OLED_UNFILLED);

    OLED_UpdateArea(0, 0, 128, 64);
    g_frame_oldx = g_frame_x;              /* 整页重画后，旧框位置=当前位置 */
}

/* ---- 刷新角度显示（节流调用） ---- */
static void Setup_RefreshAngle(void)
{
    float pos = 0;

    if (!Motor_GetPosition(&pos))
        return;
    OLED_ShowNum(80, 16, (u32)pos, 3, OLED_8X16);   /* 第二行"当前角度:"后 */
    OLED_UpdateArea(80, 16, 24, 16);
}

/* ---- 编辑界面 8ms 心跳：保存提示计时 + 方向框滑动 + 角度刷新 ---- */
static void Setup_EditTick(void)
{
    if (g_save_show)
    {
        if (++g_save_tick >= SETUP_SAVE_TICKS)
        {
            g_save_show = 0;
            Setup_DrawEdit();
        }
        return;
    }

    /* 方向框滑动：局部刷新，不读电机、不全屏刷 */
    if (g_frame_act)
    {
        u8 x0, w;

        g_frame_oldx = g_frame_x;              /* 记旧框位置 */
        if (g_frame_x < g_frame_tg)
        {
            g_frame_x = (u8)(g_frame_x + FRAME_STEP);
            if (g_frame_x >= g_frame_tg)
            {
                g_frame_x  = g_frame_tg;
                g_frame_act = 0;
            }
        }
        else if (g_frame_x > g_frame_tg)
        {
            g_frame_x = (u8)(g_frame_x - FRAME_STEP);
            if (g_frame_x <= g_frame_tg)
            {
                g_frame_x  = g_frame_tg;
                g_frame_act = 0;
            }
        }
        else
            g_frame_act = 0;

        /* 合并旧框→新框区域：擦掉旧框 → 补画三角 → 画新框 → 局部推送 */
        x0 = (g_frame_oldx < g_frame_x) ? g_frame_oldx : g_frame_x;
        w  = (u8)((g_frame_oldx > g_frame_x ? g_frame_oldx : g_frame_x) - x0 + FRAME_SIZE);

        OLED_ClearArea(x0, FRAME_Y, w, FRAME_SIZE);
        OLED_ShowImage(ARROW_UP_X, ARROW_Y, 16, 16, SetupArrowUpIcon);
        OLED_ShowImage(ARROW_DN_X, ARROW_Y, 16, 16, SetupArrowDnIcon);
        OLED_DrawRect(g_frame_x, FRAME_Y, FRAME_SIZE, FRAME_SIZE, OLED_UNFILLED);
        OLED_UpdateArea(x0, FRAME_Y, w, FRAME_SIZE);
        return;
    }

    /* 角度刷新节流：约 96ms 一次（这里才读电机，阻塞只在节流时发生） */
    if (++g_ang_tick >= 12)
    {
        g_ang_tick = 0;
        Setup_RefreshAngle();
    }
}

/* 动画帧：主循环每 ~8ms 调一次 */
void Setup_AnimTick(void)
{
    u8 y_old, y_new, y_top, y_bot, h;

    if (g_setup_mode == SETUP_MODE_EDIT)
    {
        Setup_EditTick();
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

    /* 旧位置取消反色 + 新位置反色，合并区域一次推送 */
    OLED_ReverseArea(0, y_old, 128, SETUP_ROW_H);
    OLED_ReverseArea(0, y_new, 128, SETUP_ROW_H);

    y_top = (y_old < y_new) ? y_old : y_new;
    y_bot = (y_old > y_new) ? y_old : y_new;
    h     = (u8)(y_bot - y_top + SETUP_ROW_H);
    OLED_UpdateArea(0, y_top, 128, h);
}

/* 上键：菜单模式移高亮；编辑模式忽略（点动走 PRESS 事件） */
AppState_t Setup_OnKeyUp(void)
{
    u8 idx;

    if (g_setup_mode == SETUP_MODE_EDIT)
        return STATE_SETUP;

    idx = (g_menu_index == 0) ? (u8)(SETUP_MENU_SIZE - 1) : (u8)(g_menu_index - 1);
    Setup_MoveTo(idx);
    return STATE_SETUP;
}

/* 下键：同上 */
AppState_t Setup_OnKeyDown(void)
{
    u8 idx;

    if (g_setup_mode == SETUP_MODE_EDIT)
        return STATE_SETUP;

    idx = (u8)((g_menu_index + 1) % SETUP_MENU_SIZE);
    Setup_MoveTo(idx);
    return STATE_SETUP;
}

/* 确认键：菜单模式进入选项；编辑模式忽略 */
AppState_t Setup_OnConfirm(void)
{
    const SetupItem_t *item;

    if (g_setup_mode == SETUP_MODE_EDIT)
        return STATE_SETUP;

    item = &g_setup_menu[g_menu_index];

    if (item->type == SETUP_ITEM_LEARN)
        return STATE_LEARN;

    if (item->type == SETUP_ITEM_LANG)
    {
        g_lang_cn = !g_lang_cn;
        Setup_ShowMenu();
        return STATE_SETUP;
    }

    /* 数值项：进入编辑界面（先做上下限位角度，其它项界面以后细分） */
    if (item->type == SETUP_ITEM_NUM)
    {
        g_edit_item  = g_menu_index;
        g_setup_mode = SETUP_MODE_EDIT;
        g_save_show  = 0;
        g_frame_x    = FRAME_LEFT;   /* 方向框复位：默认框住上 */
        g_frame_tg   = FRAME_LEFT;
        g_frame_act  = 0;
        Motor_Stop();
        Setup_DrawEdit();
    }
    return STATE_SETUP;
}

/* 返回键：编辑模式退出回菜单；菜单模式回 Work */
AppState_t Setup_OnBack(void)
{
    if (g_setup_mode == SETUP_MODE_EDIT)
    {
        Motor_Stop();
        g_setup_mode = SETUP_MODE_MENU;
        Setup_ShowMenu();
        return STATE_SETUP;
    }
    return STATE_WORK;
}

/* ---- 点动事件响应：按下转、松开停；方向框滑向所选方向 ---- */
AppState_t Setup_JogUp(void)
{
    if (g_setup_mode == SETUP_MODE_EDIT)
    {
        Motor_Jog(1);              /* 正转（上） */
        if (g_frame_x != FRAME_LEFT)   /* 框滑到左：指示向上 */
        {
            g_frame_tg  = FRAME_LEFT;
            g_frame_act = 1;
        }
    }
    return STATE_SETUP;
}

AppState_t Setup_JogDn(void)
{
    if (g_setup_mode == SETUP_MODE_EDIT)
    {
        Motor_Jog(2);              /* 反转（下） */
        if (g_frame_x != FRAME_RIGHT)  /* 框滑到右：指示向下 */
        {
            g_frame_tg  = FRAME_RIGHT;
            g_frame_act = 1;
        }
    }
    return STATE_SETUP;
}

AppState_t Setup_JogStop(void)
{
    if (g_setup_mode == SETUP_MODE_EDIT)
        Motor_Jog(0);              /* 停（方向框保持不动） */
    return STATE_SETUP;
}

/* ---- 长按确认：保存当前角度 ---- */
AppState_t Setup_OnSaveLong(void)
{
    if (g_setup_mode != SETUP_MODE_EDIT)
        return STATE_SETUP;          /* 菜单模式长按确认：无操作 */

    Motor_Stop();
    /* TODO: 把当前角度存 EEPROM，对应 g_edit_item 的上下限位 */

    g_save_show = 1;
    g_save_tick = 0;
    OLED_Clear();
    OLED_ShowString(48, 24, (char *)(g_lang_cn ? "保存" : "Save"), OLED_8X16);
    OLED_UpdateArea(0, 0, 128, 64);
    return STATE_SETUP;
}
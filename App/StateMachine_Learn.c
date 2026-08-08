#include "StateMachine_Learn.h"
#include "OLED.h"

/* ---- 菜单项 ---- */
#define LEARN_ITEM_START   0
#define LEARN_ITEM_LIST    1
#define LEARN_ITEM_SIZE    2
#define LEARN_ROW_H        16               /* 8x16 行高 */
#define LEARN_LIST_Y       16               /* 列表起始 Y（标题占 16px） */
#define LEARN_HL_STEP      4                /* 每帧滑 4px，一行 4 帧滑完（8ms/帧） */

/* ---- 当前状态 ---- */
static u8 g_learn_index = 0;   /* 当前选中项 */
static u8 g_hl_y       = LEARN_LIST_Y;     /* 高亮条当前 Y */
static u8 g_hl_target  = LEARN_LIST_Y;     /* 高亮条目标 Y */
static u8 g_hl_active  = 0;                /* 动画进行中 */

/* 画菜单：两项，高亮行反色 */
static void Learn_DrawList(void)
{
    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, RemoteIcon);        /* 左上：遥控器 */
    OLED_ShowString(96, 0, (char *)(g_lang_cn ? "配对" : "Pair"), OLED_8X16);       /* 右上：配对 */
    OLED_ShowString(16, 16, (char *)(g_lang_cn ? "开始配对" : "StartPair"), OLED_8X16);
    OLED_ShowString(16, 32, (char *)(g_lang_cn ? "配对列表" : "PairList"), OLED_8X16);

    g_hl_y      = (u8)(LEARN_LIST_Y + g_learn_index * LEARN_ROW_H);
    g_hl_target = g_hl_y;
    OLED_ReverseArea(0, g_hl_y, 128, LEARN_ROW_H);   /* 反色 = 选中 */
    OLED_UpdateArea(0, 0, 128, 64);   /* full refresh, include title row */
}

/* 进入 Learn：菜单回第一项（xdata 不自动初始化，这里手动赋） */
void Learn_Init(void)
{
    g_learn_index = 0;
    g_hl_y        = LEARN_LIST_Y;
    g_hl_target   = LEARN_LIST_Y;
    g_hl_active   = 0;
    Learn_DrawList();
}

/* 移动选中：启动滑动动画 */
static void Learn_MoveTo(u8 idx)
{
    g_learn_index = idx;
    g_hl_target   = (u8)(LEARN_LIST_Y + idx * LEARN_ROW_H);
    g_hl_active   = 1;
}

/* 动画帧：主循环每 ~8ms 调一次（跟 Setup_AnimTick 并列） */
void Learn_AnimTick(void)
{
    u8 y_old, y_new, y_top, y_bot, h;

    if (!g_hl_active || g_hl_y == g_hl_target)
    {
        g_hl_active = 0;
        return;
    }

    y_old = g_hl_y;
    if (g_hl_y < g_hl_target)
        g_hl_y = (u8)(g_hl_y + LEARN_HL_STEP);
    else
        g_hl_y = (u8)(g_hl_y - LEARN_HL_STEP);
    y_new = g_hl_y;

    /* 旧位置取消反色 + 新位置反色，合并区域一次推送 */
    OLED_ReverseArea(0, y_old, 128, LEARN_ROW_H);
    OLED_ReverseArea(0, y_new, 128, LEARN_ROW_H);

    y_top = (y_old < y_new) ? y_old : y_new;
    y_bot = (y_old > y_new) ? y_old : y_new;
    h     = (u8)(y_bot - y_top + LEARN_ROW_H);
    OLED_UpdateArea(0, y_top, 128, h);
}

/* 上键：循环上一项 */
AppState_t Learn_OnKeyUp(void)
{
    u8 idx = (g_learn_index == 0) ? (u8)(LEARN_ITEM_SIZE - 1) : (u8)(g_learn_index - 1);
    Learn_MoveTo(idx);
    return STATE_LEARN;
}

/* 下键：循环下一项 */
AppState_t Learn_OnKeyDown(void)
{
    u8 idx = (u8)((g_learn_index + 1) % LEARN_ITEM_SIZE);
    Learn_MoveTo(idx);
    return STATE_LEARN;
}

/* 确认键（Confirm）：按选中项分发 */
AppState_t Learn_OnConfirm(void)
{
    if (g_learn_index == LEARN_ITEM_START)
    {
        /* TODO: 开始配对流程 */
    }
    else
    {
        /* TODO: 配对列表 */
    }
    return STATE_LEARN;
}

/* 返回键（Return）：回 Setup */
AppState_t Learn_OnBack(void)
{
    return STATE_SETUP;
}
/**
 * @file    StateMachine_Learn.c
 * @brief   遥控配对（Learn）流程
 * @note    子模式：菜单 -> 逐键配对（上/下/停/确认，每键两次一致才存）
 *                -> 配对列表（长按确认删除设备）。
 *          学习期间 wl531 进学习模式：只吐原始码、虚拟键层关闭；
 *          4 键全部学完才真正保存；中途返回/超时均不落盘。
 */

#include "StateMachine_Learn.h"
#include "Debug.h"
#include "OLED.h"
#include "Key.h"
#include "wl531.h"
#include "RcPair.h"

/* 1=由限位模式外部调用 Learn（不依赖编码器 SM_GetState） */
u8 g_learn_external = 0;
/* "遥控"/"RC" 前缀——用字节数组而非字符串字面量，避开 C51 对含高字节字面量的合并 bug（?SC_0 别名） */
static char code S_CN_PREF[] = {0xD2,0xA3,0xBF,0xD8,0x00};   /* "遥控"（GB2312） */
static char code S_EN_PREF[] = {0x52,0x43,0x00};             /* "RC" */

/* ---- 菜单项 ---- */
#define LEARN_ITEM_START   0
#define LEARN_ITEM_LIST    1
#define LEARN_ITEM_SIZE    2
#define LEARN_ROW_H        16               /* 8x16 行高 */
#define LEARN_LIST_Y       16               /* 列表起始 Y（标题占 16px） */
#define LEARN_HL_STEP      4                /* 每帧滑 4px，一行 4 帧滑完（8ms/帧） */

/* ---- 子模式 ---- */
#define LEARN_SUB_MENU     0    /* 开始配对 / 配对列表 */
#define LEARN_SUB_PAIR     1    /* 逐键学习中 */
#define LEARN_SUB_LIST     2    /* 配对列表 */
#define LEARN_SUB_MSG      3    /* 提示停留（约 1s 后自动跳转） */

/* ---- 配对键（与 RcPair.h 键序号一致） ---- */
#define LEARN_KEY_UP       0
#define LEARN_KEY_DN       1
#define LEARN_KEY_STOP     2
#define LEARN_KEY_OK       3

/* ---- 提示消息 ---- */
#define LEARN_MSG_FULL     0    /* 已满 */
#define LEARN_MSG_OK       1    /* 配对成功 */
#define LEARN_MSG_AGAIN    2    /* 两次不一致（回配对等待） */
#define LEARN_MSG_TIMEOUT  3    /* 超时 */

#define LEARN_MSG_TICK         125   /* 提示停留约 1s（8ms x 125） */
#define LEARN_TIMEOUT_TICK     3750  /* 学习等待 30s（8ms x 3750） */
#define LEARN_HOLD_TIME_TICK    340   /* 长按确认时长约 2.7s（8ms x 340），界面提示按 3 秒 */
#define LEARN_HOLD_MAX_GAP      31    /* 密集帧判定：间隔 <= 250ms（8ms x 31），大于按住重复帧间隔 */
#define LEARN_HOLD_MIN_FRAMES   12    /* 长按期间至少 12 帧同值才算有效 */

/* ---- 菜单动画状态 ---- */
static u8 g_learn_index = 0;   /* 当前选中项 */
static u8 g_hl_y        = LEARN_LIST_Y;     /* 高亮条当前 Y */
static u8 g_hl_target   = LEARN_LIST_Y;     /* 高亮条目标 Y */
static u8 g_hl_active   = 0;                /* 动画进行中 */

/* ---- 流程状态 ---- */
static u8  g_learn_sub;        /* 子模式 */
static u8  g_pair_key;         /* 正在学的键 0..3 */
static u32 g_pair_code[4];     /* 4 键累计码（学完统一写入） */
static u16 g_pair_tick;        /* 超时计时（8ms 单位） */
static u16 g_pair_gap;         /* 距上次收码间隔（8ms 单位） */
static u32 g_pair_hold_code;   /* 长按中的码（0xFFFFFFFF=无效） */
static u8  g_pair_hold_cnt;    /* 长按同值帧计数 */
static u16 g_pair_hold_tick;   /* 长按累计时长（8ms 单位） */
static u8  g_pair_need_release; /* 上一键完成后需先松开再学下一键 */
static u8  g_msg_id;           /* 当前提示 */
static u8  g_msg_ret_pair;     /* 提示后 1=回配对等待 0=回菜单 */
static u16 g_msg_tick;
static u8  g_list_index;       /* 列表选中设备 */

/**
 * @brief 当前学习键的提示文本
 * @return 中/英文提示字符串
 */
static char *Learn_PairKeyText(void)
{
    switch (g_pair_key)
    {
    case LEARN_KEY_UP:    return (char *)(g_lang_cn ? "长按上键3秒"   : "Hold UP 3s");
    case LEARN_KEY_DN:    return (char *)(g_lang_cn ? "长按下键3秒"   : "Hold DN 3s");
    case LEARN_KEY_STOP:  return (char *)(g_lang_cn ? "长按停键3秒"   : "Hold STOP 3s");
    default:              return (char *)(g_lang_cn ? "长按确认键3秒" : "Hold OK 3s");
    }
}

/**
 * @brief 当前提示消息文本
 * @return 中/英文提示字符串
 */
static char *Learn_MsgText(void)
{
    switch (g_msg_id)
    {
    case LEARN_MSG_FULL:   return (char *)(g_lang_cn ? "已满"       : "Full");
    case LEARN_MSG_OK:     return (char *)(g_lang_cn ? "配对成功"   : "Pair OK");
    case LEARN_MSG_AGAIN:  return (char *)(g_lang_cn ? "两次不一致" : "Mismatch");
    default:               return (char *)(g_lang_cn ? "超时"       : "Timeout");
    }
}

/**
 * @brief 画菜单：两项，高亮行反色
 */
static void Learn_DrawList(void)
{
    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, RemoteIcon);        /* 左上：遥控器 */
    OLED_ShowString(96, 0, (char *)(g_lang_cn ? "配对" : "Pair"), OLED_8X16);
    OLED_ShowString(16, 16, (char *)(g_lang_cn ? "开始配对" : "StartPair"), OLED_8X16);
    OLED_ShowString(16, 32, (char *)(g_lang_cn ? "配对列表" : "PairList"), OLED_8X16);

    g_hl_y      = (u8)(LEARN_LIST_Y + g_learn_index * LEARN_ROW_H);
    g_hl_target = g_hl_y;
    OLED_ReverseArea(0, g_hl_y, 128, LEARN_ROW_H);   /* 反色 = 选中 */
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 画配对提示（当前键长按引导）
 */
static void Learn_DrawPairPrompt(void)
{
    OLED_Clear();
    OLED_ShowString(16, 8,  (char *)(g_lang_cn ? "遥控配对" : "Pair"), OLED_8X16);
    OLED_ShowString(16, 32, Learn_PairKeyText(), OLED_8X16);
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 画配对列表：3 行 x 2 列（最多 6 格 >= 5 设备），选中格反色
 */
static void Learn_DrawListDevices(void)
{
    u8 n = RcPair_Count();
    u8 i;
    char buf[6];   /* "遥控1" = 4 字节 + 数字 + '\0' */

    OLED_Clear();
    OLED_ShowString(16, 0, (char *)(g_lang_cn ? "配对列表" : "PairList"), OLED_8X16);

    if (n == 0)
    {
        OLED_ShowString(16, 24, (char *)(g_lang_cn ? "空" : "Empty"), OLED_8X16);
    }
    else
    {
        for (i = 0; i < n; i++)
        {
            char *s = (char *)(g_lang_cn ? S_CN_PREF : S_EN_PREF);
            u8 j = 0;
            while (s[j]) { buf[j] = s[j]; j++; }
            buf[j++] = (char)('0' + i + 1);
            buf[j]   = 0;
            OLED_ShowString((u8)(8 + (i % 2) * 64),
                            (u8)(16 + (i / 2) * 16), buf, OLED_8X16);
        }
        OLED_ReverseArea((u8)(8 + (g_list_index % 2) * 64),
                         (u8)(16 + (g_list_index / 2) * 16), 40, 16);
    }
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 显示提示，约 1s 后自动跳转
 * @param id       提示消息 id
 * @param ret_pair 1=回配对等待（同键重学） 0=回菜单
 */
static void Learn_ShowMsg(u8 id, u8 ret_pair)
{
    g_learn_sub    = LEARN_SUB_MSG;
    g_msg_id       = id;
    g_msg_ret_pair = ret_pair;
    g_msg_tick     = 0;

    OLED_Clear();
    OLED_ShowString(16, 24, Learn_MsgText(), OLED_8X16);
    OLED_UpdateArea(0, 0, 128, 64);
}

/**
 * @brief 开始配对：进学习模式，清残留事件
 */
static void Learn_StartPair(void)
{
    g_learn_sub   = LEARN_SUB_PAIR;
    APP_LOG(printf("PAIR start\r\n"));
    g_pair_key    = LEARN_KEY_UP;
    g_pair_tick      = 0;
    g_pair_gap       = 0;
    g_pair_hold_code = 0xFFFFFFFF;   /* 无效码：首帧建立基准 */
    g_pair_hold_cnt  = 0;
    g_pair_hold_tick = 0;
    g_pair_need_release = 0;
    Wl531_SetLearnMode(1);
    Wl531_GetLearnCode();   /* 再清一次可能已解完的残留帧 */
    Key_ClearAll();
    Learn_DrawPairPrompt();
}

/**
 * @brief 结束配对：退出学习模式，清残留事件（不落盘）
 */
static void Learn_StopPair(void)
{
    Wl531_SetLearnMode(0);
    Key_ClearAll();
}

/**
 * @brief 当前键两次一致：存下并学下一个键；4 键全学完才真正保存
 * @param code24 已确认一致的 24bit 码
 */
static void Learn_SaveCurrentKey(u32 code24)
{
    APP_LOG(printf("SAVE key=%u\r\n", (u16)g_pair_key));
    g_pair_code[g_pair_key] = code24;
    g_pair_key++;
    g_pair_tick      = 0;
    g_pair_hold_code = 0xFFFFFFFF;   /* 下一键重新长按 */
    g_pair_hold_cnt  = 0;
    g_pair_hold_tick = 0;
    g_pair_need_release = 1;   /* 本键完成：必须松开才能学下一键 */

    if (g_pair_key >= 4)
    {
        u8 slot = RcPair_Add(g_pair_code[0], g_pair_code[1],
                             g_pair_code[2], g_pair_code[3]);
        Learn_StopPair();
        Learn_ShowMsg((slot == 0xFF) ? LEARN_MSG_FULL : LEARN_MSG_OK, 0);
    }
    else
    {
        Learn_DrawPairPrompt();
    }
}

/**
 * @brief 进入 Learn：回菜单第一项
 * @note   xdata 不自动初始化，这里手动赋值
 */
void Learn_Init(void)
{
    g_learn_index = 0;
    g_hl_y        = LEARN_LIST_Y;
    g_hl_target   = LEARN_LIST_Y;
    g_hl_active   = 0;
    g_learn_sub   = LEARN_SUB_MENU;
    g_list_index  = 0;
    Wl531_SetLearnMode(0);   /* 防上次残留学习模式 */
    Key_ClearAll();
    Learn_DrawList();
    /* 临时加到 Learn_Init() 里，串口看实际值 */
}

/**
 * @brief 移动菜单选中项：启动滑动动画
 * @param idx 目标项索引
 */
static void Learn_MoveTo(u8 idx)
{
    g_learn_index = idx;
    g_hl_target   = (u8)(LEARN_LIST_Y + idx * LEARN_ROW_H);
    g_hl_active   = 1;
}

/**
 * @brief 8ms 帧：菜单动画 / 配对收码与超时 / 提示停留
 */
void Learn_AnimTick(void)
{
    if (SM_GetState() != STATE_LEARN && !g_learn_external)   /* 编码器或限位模式都可驱动 */
        return;

    if (g_learn_sub == LEARN_SUB_MENU)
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

        OLED_ReverseArea(0, y_old, 128, LEARN_ROW_H);
        OLED_ReverseArea(0, y_new, 128, LEARN_ROW_H);

        y_top = (y_old < y_new) ? y_old : y_new;
        y_bot = (y_old > y_new) ? y_old : y_new;
        h     = (u8)(y_bot - y_top + LEARN_ROW_H);
        OLED_UpdateArea(0, y_top, 128, h);
        return;
    }

    if (g_learn_sub == LEARN_SUB_MSG)
    {
        if (++g_msg_tick >= LEARN_MSG_TICK)
        {
            if (g_msg_ret_pair)
            {
                /* 回配对等待：同键重学 */
                g_learn_sub = LEARN_SUB_PAIR;
                g_pair_tick      = 0;
                g_pair_gap       = 0;
                g_pair_hold_code = 0xFFFFFFFF;
                g_pair_hold_cnt  = 0;
                g_pair_hold_tick = 0;
                Wl531_GetLearnCode();   /* 丢弃提示期间积压的旧帧 */
                Learn_DrawPairPrompt();
            }
            else
            {
                g_learn_sub = LEARN_SUB_MENU;
                Learn_DrawList();
            }
        }
        return;
    }

    if (g_learn_sub == LEARN_SUB_PAIR)
    {
        Wl531_Result res;

        res = Wl531_GetLearnCode();   /* 学习模式原始码 */

        if (res.valid)
            APP_LOG(printf("P v=%04X%04X gap=%u hc=%u ht=%u tk=%u\r\n",
                   (u16)(res.value >> 16), (u16)(res.value & 0xFFFF),
                   g_pair_gap, (u16)g_pair_hold_cnt, (u16)g_pair_hold_tick, (u16)g_pair_tick));

        if (res.valid)
        {
            g_pair_tick = 0;                       /* 有码：重置超时 */

            if (g_pair_need_release)
                return;                            /* 上一键完成：等松开再学下一键 */

            if (g_pair_gap <= LEARN_HOLD_MAX_GAP)
            {
                /* 密集帧（间隔 <= 250ms）：持续按住中 */
                if (res.value == g_pair_hold_code)
                {
                    g_pair_hold_tick += g_pair_gap;   /* 长按时长累计 */
                    g_pair_hold_cnt++;
                }
                else
                {
                    g_pair_hold_code = res.value;     /* 换码：重新起算 */
                    g_pair_hold_tick = g_pair_gap;
                    g_pair_hold_cnt  = 1;
                }
            }
            else
            {
                /* 间歇帧（间隔 > 250ms）：噪音或松手后重按 */
                if (res.value == g_pair_hold_code)
                {
                    g_pair_hold_tick = 0;             /* 同码间歇：清零防噪音累计 */
                    g_pair_hold_cnt  = 1;
                }
                else if (g_pair_hold_code == 0xFFFFFFFF)
                {
                    g_pair_hold_code = res.value;     /* 首帧建立基准 */
                    g_pair_hold_tick = 0;
                    g_pair_hold_cnt  = 1;
                }
                /* 其它异码间歇帧：忽略 */
            }
            g_pair_gap = 0;

            /* 长按满约 3 秒且同值帧数足够：该键配对成功 */
            if (g_pair_hold_tick >= LEARN_HOLD_TIME_TICK &&
                g_pair_hold_cnt  >= LEARN_HOLD_MIN_FRAMES)
            {
                Learn_SaveCurrentKey(res.value);
            }
        }
        else
        {
            if (g_pair_gap < 0xFFFF)
                g_pair_gap++;
            if (g_pair_need_release && g_pair_gap >= LEARN_HOLD_MAX_GAP)
                g_pair_need_release = 0;           /* 已松开：允许下一键长按 */
            if (++g_pair_tick >= LEARN_TIMEOUT_TICK)
            {
                Learn_StopPair();
                Learn_ShowMsg(LEARN_MSG_TIMEOUT, 0);   /* 30s 无码退回菜单 */
            }
        }
    }
}

/**
 * @brief 上键：菜单循环上一项 / 列表上一台设备
 * @return 新状态（仍是 STATE_LEARN）
 */
AppState_t Learn_OnKeyUp(void)
{
    if (g_learn_sub == LEARN_SUB_LIST)
    {
        if (RcPair_Count() > 0)
        {
            g_list_index = (g_list_index == 0) ? (u8)(RcPair_Count() - 1) : (u8)(g_list_index - 1);
            Learn_DrawListDevices();
        }
    }
    else if (g_learn_sub == LEARN_SUB_MENU)
    {
        u8 idx = (g_learn_index == 0) ? (u8)(LEARN_ITEM_SIZE - 1) : (u8)(g_learn_index - 1);
        Learn_MoveTo(idx);
    }
    return STATE_LEARN;
}

/**
 * @brief 下键：菜单循环下一项 / 列表下一台设备
 * @return 新状态（仍是 STATE_LEARN）
 */
AppState_t Learn_OnKeyDown(void)
{
    if (g_learn_sub == LEARN_SUB_LIST)
    {
        u8 n = RcPair_Count();
        if (n > 0)
        {
            g_list_index = (u8)((g_list_index + 1) % n);
            Learn_DrawListDevices();
        }
    }
    else if (g_learn_sub == LEARN_SUB_MENU)
    {
        u8 idx = (u8)((g_learn_index + 1) % LEARN_ITEM_SIZE);
        Learn_MoveTo(idx);
    }
    return STATE_LEARN;
}

/**
 * @brief 确认键：按子模式分发
 * @return 新状态（仍是 STATE_LEARN）
 */
AppState_t Learn_OnConfirm(void)
{
    if (g_learn_sub == LEARN_SUB_MENU)
    {
        if (g_learn_index == LEARN_ITEM_START)
        {
            if (RcPair_IsFull())
                Learn_ShowMsg(LEARN_MSG_FULL, 0);   /* 满 5 个提示已满 */
            else
                Learn_StartPair();
        }
        else
        {
            g_learn_sub  = LEARN_SUB_LIST;          /* 进配对列表 */
            g_list_index = 0;
            Learn_DrawListDevices();
        }
    }
    return STATE_LEARN;
}

/**
 * @brief 长按确认：配对列表里删除选中设备
 * @return 新状态（仍是 STATE_LEARN）
 */
AppState_t Learn_OnConfirmLong(void)
{
    if (g_learn_sub == LEARN_SUB_LIST && RcPair_Count() > 0)
    {
        RcPair_Remove(g_list_index);
        if (g_list_index >= RcPair_Count() && RcPair_Count() > 0)
            g_list_index = (u8)(RcPair_Count() - 1);
        Learn_DrawListDevices();
    }
    return STATE_LEARN;
}

/**
 * @brief 返回键：菜单->Setup；配对中/提示中->放弃回菜单（不保存）；列表->菜单
 * @return 新状态
 */
AppState_t Learn_OnBack(void)
{
    switch (g_learn_sub)
    {
    case LEARN_SUB_MENU:
        return STATE_SETUP;
    case LEARN_SUB_PAIR:
        Learn_StopPair();
        g_learn_sub = LEARN_SUB_MENU;
        Learn_DrawList();
        break;
    case LEARN_SUB_LIST:
        g_learn_sub = LEARN_SUB_MENU;
        Learn_DrawList();
        break;
    case LEARN_SUB_MSG:
        if (g_msg_ret_pair)      /* 不一致提示中按返回：也要退出学习模式 */
            Learn_StopPair();
        g_learn_sub = LEARN_SUB_MENU;
        Learn_DrawList();
        break;
    }
    return STATE_LEARN;
}

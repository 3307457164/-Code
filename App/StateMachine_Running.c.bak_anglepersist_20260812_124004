/**
 * @file    StateMachine_Running.c
 * @brief   运行状态 - 开门/关门/停止界面（视频播放器风格）
 *          开门：左上两根竖条 + "运行"，中间大上箭头
 *          关门：同上，中间大下箭头
 *          停止：左上暂停三角，右上无字，中间大正方形（按停止停留，不切回主界面）
 *          电机到位(EVENT_RUN_COMPLETE) -> 回 Work 主界面
 */

#include "StateMachine_Running.h"
#include "StateMachine_Work.h"
#include "OLED.h"

/* 运行模式：Work_OnKeyUp/Work_OnKeyDown 进入前设置 */
static u8 g_run_mode = RUN_MODE_OPEN;

/* ---- 启动开门：由转换表直接调用，参数自己定 ---- */
AppState_t Running_StartOpen(void)
{
    if (g_run_mode != RUN_MODE_OPEN)
    {
        g_run_mode = RUN_MODE_OPEN;
        Running_Entry();        /* 停止界面按上键：重画开门界面继续 */
    }
    return STATE_RUNNING;
}

/* ---- 启动关门 ---- */
AppState_t Running_StartClose(void)
{
    if (g_run_mode != RUN_MODE_CLOSE)
    {
        g_run_mode = RUN_MODE_CLOSE;
        Running_Entry();        /* 停止界面按上键：重画开门界面继续 */
    }
    return STATE_RUNNING;
}

/* ---- 底部实时行（角度/速度） ---- */
static void Running_DrawBottom(void)
{
    OLED_ShowString(0, 48, (char *)(g_lang_cn ? "角度:" : "Angle:"), OLED_8X16);
    OLED_ShowString(70, 48, (char *)(g_lang_cn ? "速度:" : "Speed:"), OLED_8X16);
}

/* ---- 进入 Running：按模式画界面 ---- */
void Running_Entry(void)
{
    OLED_Clear();

    if (g_run_mode == RUN_MODE_OPEN)
    {
        OLED_ShowImage(0, 0, 16, 16, RunIcon);          /* 左上：两根竖条（运行中） */
        OLED_ShowString(96, 0, (char *)(g_lang_cn ? "运行" : "Run"), OLED_8X16);  /* 右上：运行 */
        OLED_ShowImage(48, 16, 32, 32, ArrowUpIcon);    /* 中间：大上箭头 */
    }
    else if (g_run_mode == RUN_MODE_CLOSE)
    {
        OLED_ShowImage(0, 0, 16, 16, RunIcon);          /* 左上：两根竖条（运行中） */
        OLED_ShowString(96, 0, (char *)(g_lang_cn ? "运行" : "Run"), OLED_8X16);  /* 右上：运行 */
        OLED_ShowImage(48, 16, 32, 32, ArrowDownIcon);  /* 中间：大下箭头 */
    }
    else /* RUN_MODE_STOP */
    {
        OLED_ShowImage(0, 0, 16, 16, StopIcon);         /* 左上：暂停三角（左竖右尖） */
        /* 右上角不显示汉字 */
        OLED_DrawRect(48, 16, 32, 32, OLED_FILLED);     /* 中间：大正方形 */
    }

    Running_DrawBottom();
    OLED_UpdateArea(0, 0, 128, 64);
}

/* 返回键：第一次按 -> 切到停止界面（停留在 Running，不切回主界面）；
 *         停止界面再按一次 -> 回主界面 */
AppState_t Running_OnReturn(void)
{
    if (g_run_mode != RUN_MODE_STOP)
    {
        g_run_mode = RUN_MODE_STOP;
        Running_Entry();            /* 重画停止界面 */
        return STATE_RUNNING;
    }
    return STATE_WORK;              /* 再按一次停止：退出回主界面 */
}

/* 电机到位：开门/关门完成回主界面；停止界面忽略该事件 */
AppState_t Running_OnComplete(void)
{
    if (g_run_mode == RUN_MODE_STOP)
        return STATE_RUNNING;
    return STATE_WORK;
}


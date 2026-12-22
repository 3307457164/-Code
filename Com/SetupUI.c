#include "SetupUI.h"
#include "OLED.h"
#include "Eeprom.h"
#include "RcPair.h"

extern u8 g_lang_cn;

char SetupUI_SpdStr[6];
static u8 xdata s_txt_bmp[80];

u8 SetupUI_TextWidth(const char *str)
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

void SetupUI_SpeedToStr(u8 v, u8 unit)
{
    u8 i = 0;

    if (v >= 100)
    {
        SetupUI_SpdStr[i++] = '1';
        v %= 100;
        SetupUI_SpdStr[i++] = (char)('0' + v / 10);
        v %= 10;
    }
    else if (v >= 10)
    {
        SetupUI_SpdStr[i++] = (char)('0' + v / 10);
        v %= 10;
    }

    SetupUI_SpdStr[i++] = (char)('0' + v);
    if (unit)
    {
        SetupUI_SpdStr[i++] = 'c';
        SetupUI_SpdStr[i++] = 'm';
    }
    else
    {
        SetupUI_SpdStr[i++] = 'H';
        SetupUI_SpdStr[i++] = 'z';
    }
    SetupUI_SpdStr[i] = 0;
}

void SetupUI_TextToBmp(const char *str, u8 inv)
{
    u8 col, p, i, c;

    for (col = 0; col < 5; col++)
    {
        c = (u8)str[col];
        if (c == 0 || c < ' ' || c > '~') c = ' ';
        for (p = 0; p < 2; p++)
            for (i = 0; i < 8; i++)
                s_txt_bmp[p * 40 + col * 8 + i] = inv ?
                    (u8)~OLED_F8x16[c - ' '][i + p * 8] :
                    OLED_F8x16[c - ' '][i + p * 8];
    }
}

void SetupUI_DrawTextClip(u8 x, int16 yy, u8 w, u8 h)
{
    int16 ty;
    u8 i, j;

    for (j = 0; j < h; j++)
    {
        ty = yy + j;
        if (ty < 0 || ty > 63)
            continue;
        for (i = 0; i < w; i++)
        {
            if (s_txt_bmp[(j >> 3) * w + i] & (1 << (j & 7)))
                OLED_DrawPoint(x + i, (u8)ty);
        }
    }
}

void SetupUI_DrawHeight(u16 height)
{
    OLED_Clear();
    OLED_ShowString(0, 0, (char *)(g_lang_cn ? "门高:" : "DoorH:"), OLED_8X16);
    OLED_ShowNum(44, 24, height, 3, OLED_8X16);
    OLED_ShowString(68, 24, "cm", OLED_8X16);
    OLED_Update();
}

void SetupUI_DrawTurn(u8 rev)
{
    OLED_Clear();
    if (g_lang_cn)
    {
        OLED_ShowString(16, 0, (char *)"切换电机转向", OLED_8X16);
        OLED_ShowString(48, 16, (char *)(rev ? "反转" : "顺转"), OLED_8X16);
        OLED_ShowString(28, 32, (char *)"上键:顺转", OLED_8X16);
        OLED_ShowString(28, 48, (char *)"下键:反转", OLED_8X16);
    }
    else
    {
        OLED_ShowString(20, 0, (char *)"Turn Switch", OLED_8X16);
        OLED_ShowString(52, 16, (char *)(rev ? "REV" : "FWD"), OLED_8X16);
        OLED_ShowString(40, 32, (char *)"Up:FWD", OLED_8X16);
        OLED_ShowString(40, 48, (char *)"Dn:REV", OLED_8X16);
    }
    OLED_Update();
}

void SetupUI_DrawChoice(const char *title, const char *opt1,
                        const char *opt2, u8 selected)
{
    u8 w, x;

    OLED_Clear();
    w = SetupUI_TextWidth(title);
    x = (w >= 128) ? 0 : (u8)((128 - w) / 2);
    OLED_ShowString(x, 0, (char *)title, OLED_8X16);

    w = SetupUI_TextWidth(opt1);
    x = (w >= 128) ? 0 : (u8)((128 - w) / 2);
    OLED_ShowString(x, 16, (char *)opt1, OLED_8X16);

    w = SetupUI_TextWidth(opt2);
    x = (w >= 128) ? 0 : (u8)((128 - w) / 2);
    OLED_ShowString(x, 32, (char *)opt2, OLED_8X16);

    OLED_ReverseArea(0, selected ? 16 : 32, 128, 16);
    OLED_Update();
}

void SetupUI_DrawInterlock(u8 enabled)
{
    const char *status;
    const char *on_text;
    const char *off_text;

    if (g_lang_cn)
    {
        status   = enabled ? "互锁状态:开启" : "互锁状态:关闭";
        on_text  = "开启互锁";
        off_text = "关闭互锁";
    }
    else
    {
        status   = enabled ? "Interlock:ON" : "Interlock:OFF";
        on_text  = "Interlock ON";
        off_text = "Interlock OFF";
    }

    SetupUI_DrawChoice(status, on_text, off_text, enabled);
}

void SetupUI_DrawTwoLine(const char *line1, const char *line2)
{
    OLED_Clear();
    OLED_ShowString(0, 16, (char *)line1, OLED_8X16);
    OLED_ShowString(0, 48, (char *)line2, OLED_8X16);
    OLED_Update();
}

void SetupUI_DrawLang(void)
{
    if (g_lang_cn)
        SetupUI_DrawTwoLine("按确认键切换英文", "OK to switch EN");
    else
        SetupUI_DrawTwoLine("按确认键切换中文", "OK to switch CN");
}

void SetupUI_DrawReset(void)
{
    if (g_lang_cn)
        SetupUI_DrawTwoLine("确认恢复出厂", "长按确认执行");
    else
        SetupUI_DrawTwoLine("Factory reset?", "Hold OK / Back");
}

void SetupUI_DrawExitPrompt(void)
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

void SetupUI_ResetFactory(void)
{
    Eeprom_EraseSector(EEPROM_ADDR_PARAM);
    RcPair_Clear();
    Eeprom_SoftReset();
}

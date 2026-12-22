#ifndef __SETUP_UI_H
#define __SETUP_UI_H

#include "Type_def.h"

extern char SetupUI_SpdStr[6];

u8   SetupUI_TextWidth(const char *str);
void SetupUI_SpeedToStr(u8 v, u8 unit);
void SetupUI_TextToBmp(const char *str, u8 inv);
void SetupUI_DrawTextClip(u8 x, int16 yy, u8 w, u8 h);
void SetupUI_DrawHeight(u16 height);
void SetupUI_DrawTurn(u8 rev);
void SetupUI_DrawChoice(const char *title, const char *opt1,
                        const char *opt2, u8 selected);
void SetupUI_DrawInterlock(u8 enabled);
void SetupUI_DrawTwoLine(const char *line1, const char *line2);
void SetupUI_DrawLang(void);
void SetupUI_DrawReset(void);
void SetupUI_DrawExitPrompt(void);
void SetupUI_ResetFactory(void);

#endif

#ifndef __WTN6170_H
#define __WTN6170_H

#include "Config.h"
#include "STC8G_H_GPIO.h"
#include "STC8G_H_Delay.h"

#define WTN_CLK_PORT    GPIO_P0
#define WTN_CLK_PIN     GPIO_Pin_1
#define WTN_DATA_PORT   GPIO_P0
#define WTN_DATA_PIN    GPIO_Pin_0

void Wtn6170_Init(void);
void Wtn6170_Play(u8 addr);

#endif
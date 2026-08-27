#include "STC8H.h"
#include "Debug.h"
#include <stdio.h>
#include "Key.h"
#include "OLED.h"
#include "wl531.h"
#include "Wtn6170.h"
#include "Motor.h"
#include "SysTick.h"
#include "StateMachine.h"
#include "StateMachine_Setup.h"
#include "StateMachine_Work.h"
#include "StateMachine_Learn.h"     
#include "RcPair.h"        
#include "Param.h"    
#include "Camera.h"     

static u16 g_key_tick,g_statemachine_tick,g_anim_tick,g_pos_tick;

/* 按键事件 -> 应用事件 映射（长按事件暂时忽略） */
static AppEvent_t MapKeyToEvent(u8 key)
{
    switch (key)
    {
        case KEY_UP_SHORT:       return EVENT_KEY_UP;
        case KEY_DOWN_SHORT:     return EVENT_KEY_DOWN;
        case KEY_RETURN_SHORT:   return EVENT_KEY_RETURN;
        case KEY_CONFIRM_SHORT:  return EVENT_KEY_CONFIRM;
        case KEY_CONFIRM_LONG:   return EVENT_CONFIRM_LONG;
        case KEY_UP_PRESS:       return EVENT_KEY_UP_PRESS;
        case KEY_DOWN_PRESS:     return EVENT_KEY_DOWN_PRESS;
        case KEY_UP_RELEASE:     return EVENT_KEY_UP_RELEASE;
        case KEY_DOWN_RELEASE:   return EVENT_KEY_DOWN_RELEASE;
        case KEY_UP_LONG:        return EVENT_KEY_UP_LONG;
        case KEY_DOWN_LONG:      return EVENT_KEY_DOWN_LONG;
        default:                 return EVENT_NONE;
    }
}

static void CameraObstacle(void)//相机拍到障碍物回调函数(触发障碍物事件入队 状态机引擎取事件消费)
{
    if (SM_GetState() == STATE_RUNNING)
    {
        printf("摄像头障碍\r\n");
        EnQueue(&event_queue, EVENT_CAMERA_OBSTACLE);
    }
}

u8 dev_addr = 0;
void main()
{
    EAXSFR();
    g_key_tick = 0;
    g_statemachine_tick = 0;
    g_anim_tick = 0;
    SysTick_Init();
    RcPair_Load();   /* 上电读配对表进 RAM */
    Param_Load();//把EEPROM里保存的卷闸门参数赋值给变量
    Debug_Init();
    OLED_Init();
    Wl531_Init();
    Wtn6170_Init();
    Key_Init();
    Motor_Init();
    Camera_Init(CameraObstacle);
		OLED_BootAnimation();
    SM_Init();
    EA = 1;                 
    printf("Init Succes\r\n");
//    delay_ms(250);
//    delay_ms(250);
//    delay_ms(250);
//    delay_ms(250);
//    delay_ms(250);
//    delay_ms(250);
//    delay_ms(250);
//    delay_ms(250);
//    delay_ms(250);
//    delay_ms(250);
//    delay_ms(250);
//    delay_ms(250);
    
        /* 读设备地址 */
    if (Motor_GetDeviceAddr(&dev_addr))
        printf("addr=%02bX\r\n", dev_addr);
    else
        printf("addr=FAIL\r\n");
    while (1)
    {
        Camera_Scan();//摄像头检测是否有障碍物
        if (SysTick_Timeout(&g_pos_tick,TASK_POS_100MS))//100ms轮询位置
        {
            SM_Refresh_100ms();
        }
        if (SysTick_Timeout(&g_key_tick,TASK_KEY_10MS))//10ms按键扫描
        {   
            u8 key_event;//按键事件(长短按 双键长按等)
            //Key_Scan_10ms();
            Wl531_Key_Scan_10ms();   /* 遥控虚拟键：出 KeyEvent；配对中学习模式内部自关，其余态可用 */
            while ((key_event = Key_GetEvent()) != KEY_NONE)   /* 一次清空，不积压 */
            {
                AppEvent_t evt = MapKeyToEvent(key_event);
                if (evt != EVENT_NONE)
                {
                    //printf("按键=%u 事件=%u\r\n", (u16)key_event, (u16)evt);
                    EnQueue(&event_queue,evt);
                }
            }
        }
        if (SysTick_Timeout(&g_anim_tick,TASK_ANIM_8MS))//8msOLED显示动画刷新 
        {
            Setup_AnimTick();
            Work_AnimTick();
            Learn_AnimTick();
        }
        if (SysTick_Timeout(&g_statemachine_tick,TASK_SM_5MS))//5ms状态机引擎
        {
            SM_Run();
        }
        SM_Poll();            /* 每圈推进异步读（非阻塞） */
        Motor_JogPoll();      /* 每圈推进非阻塞点动命令序列（非阻塞） */
        delay_ms(1);
        
    }
}

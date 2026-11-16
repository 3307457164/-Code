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
#include "ModeSelect.h"
#include "LStateMachine.h"
#include "Logic.h"
#include "FS_DTU.h"
#include "string.h"

static u16 g_key_tick;

/* 按键事件 -> 应用事件 映射*/
static AppEvent_t MapKeyToEvent(u8 key)
{
    switch (key)
    {
        case KEY_UP_SHORT:       return EVENT_UP;
        case KEY_DOWN_SHORT:     return EVENT_DOWN;
        case KEY_RETURN_SHORT:   return EVENT_BACK;
        case KEY_CONFIRM_SHORT:  return EVENT_CONFIRM;
        case KEY_CONFIRM_LONG:   return EVENT_CONFIRM_LONG;
        case KEY_UP_PRESS:       return EVENT_UP_PRESS;
        case KEY_DOWN_PRESS:     return EVENT_DOWN_PRESS;
        case KEY_UP_RELEASE:     return EVENT_UP_RELEASE;
        case KEY_DOWN_RELEASE:   return EVENT_DOWN_RELEASE;
        case KEY_UP_LONG:        return EVENT_UP_LONG;
        case KEY_DOWN_LONG:      return EVENT_DOWN_LONG;
        default:                 return EVENT_NONE;
    }
}

/*@处理云端命令并映射为应用事件*/
static void HandleDtuCommand(void)
{
    FS_DTU_Command_t CloudCmd;

    while (FS_DTU_GetCommand(&CloudCmd))
    {
        if (strcmp(CloudCmd.cmd, "OPEN") == 0)
        {
            if (Logic_IsWork() && EnQueue(&event_queue, EVENT_UP))
                FS_DTU_SendAck(CloudCmd.seq, "OK");
            else
                FS_DTU_SendAck(CloudCmd.seq, "REJECT");
        }
        else if (strcmp(CloudCmd.cmd, "CLOSE") == 0)
        {
            if (Logic_IsWork() && EnQueue(&event_queue, EVENT_DOWN))
                FS_DTU_SendAck(CloudCmd.seq, "OK");
            else
                FS_DTU_SendAck(CloudCmd.seq, "REJECT");
        }
        else if (strcmp(CloudCmd.cmd, "STOP") == 0)
        {
            if (Logic_IsRunning() && EnQueue(&event_queue, EVENT_BACK))
                FS_DTU_SendAck(CloudCmd.seq, "OK");
            else
                FS_DTU_SendAck(CloudCmd.seq, "REJECT");
        }
        else
        {
            FS_DTU_SendAck(CloudCmd.seq, "REJECT");
        }
    }
}

u8 dev_addr = 0;
void main()
{
    EAXSFR();
    g_key_tick = 0;
    SysTick_Init();
    RcPair_Load();   /* 上电读配对表进 RAM */
    Param_Load();//把EEPROM里保存的卷闸门参数赋值给变量
#if APP_LOG_ENABLE
    Debug_Init();
#endif
    OLED_Init();
		OLED_ShowLogo();
    Wl531_Init();
    Wtn6170_Init();
    Key_Init();
    Motor_Init();
    //Camera_Init(CameraObstacle);
		OLED_BootAnimation();
    FS_DTU_Init();
    FS_DTU_SetMqttReady(1);   /* 模块预先配置为开机自动 MQTT 透传 */
    EA = 1;
    ModeSelect_Start();
    Logic_Init();            
    APP_LOG(printf("Init Succes\r\n"));
        /* 读设备地址 */
    if (Motor_GetDeviceAddr(&dev_addr))APP_LOG(printf("addr=%02bX\r\n", dev_addr));
    else  														 APP_LOG(printf("addr=FAIL\r\n"));
    
    while (1)
    {
        //公共任务继续放主循环扫 各个模式自己的任务放在各自自己的函数里面跑
        //Camera_Scan();//摄像头检测是否有障碍物
				FS_DTU_Task();
				HandleDtuCommand();
        if (SysTick_Timeout(&g_key_tick,TASK_KEY_10MS))//10ms遥控按键扫描
        {   
            u8 key_event;//按键事件(长短按 双键长按等)
            Wl531_Key_Scan_10ms();   /* 遥控虚拟键：出 KeyEvent；配对中学习模式内部自关，其余态可用 */
            while ((key_event = Key_GetEvent()) != KEY_NONE)   /* 一次清空，不积压 */
            {
                AppEvent_t evt = MapKeyToEvent(key_event);
                if (evt != EVENT_NONE)
                {
                    if (EnQueue(&event_queue,evt) == 0)
                        APP_LOG(printf("事件队列满 丢失事件%u\r\n", (u16)evt));
                }
            }
        }
        Logic_Run();
        delay_ms(1);
    }
}

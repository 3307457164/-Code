#include "STC8H.h"
#include "SysTick.h"
#include "Debug.h"
#include "Key.h"
#include "OLED.h"
#include "wl531.h"
#include "Wtn6170.h"
#include "Motor.h"
#include "RcPair.h"        
#include "Param.h"  
#include "FS_DTU.h"
#include "Cloud.h"
#include "EmergencyStop.h"
#include "ExternalInput.h"
#include "Interlock.h"
#include "ModeSelect.h"
#include "StateMachine.h"
#include "LStateMachine.h"
#include "Logic.h"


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
/* 云端命令处理位于 User/Cloud.c */
u8 dev_addr = 0;
void main()
{
    EAXSFR();
    g_key_tick = 0;
    SysTick_Init();
    RcPair_Load();          // 上电读配对表进 RAM
    Param_Load();           // 读取 EEPROM 中保存的参数
    EmergencyStop_Init();   // 急停按键初始化
    ExternalInput_Init();   // 外部输入端子初始化
    Interlock_Init();       // 互锁端子初始化
#if APP_LOG_ENABLE || TRACE_ENABLE
    Debug_Init();
#endif
    OLED_Init();            // 屏幕初始化
    OLED_ShowLogo();        // 显示 Logo
    Wl531_Init();           // 无线解码初始化
    Wtn6170_Init();         // 语音初始化
    Key_Init();             // 按键初始化
    Motor_Init();           // 电机通信串口初始化
    OLED_BootAnimation();   // 加载动画
    FS_DTU_Init();          // 4G 模块初始化
    LRunning_PositionReset();
    EA = 1;
    ModeSelect_Start();     // 初次开机进入出厂设置
    Logic_Init();           // 初始化状态机
    Cloud_Init();           // 初始化 4G 模块应用层
    APP_LOG(printf("Init Success\r\n"));

    /* 读设备地址 */
    if (Motor_GetDeviceAddr(&dev_addr))
        APP_LOG(printf("addr=%02bX\r\n", dev_addr));
    else
        APP_LOG(printf("addr=FAIL\r\n"));

    while (1)
    {
        //公共任务继续放主循环扫 各个模式自己的任务放在各自自己的函数里面跑
        //Camera_Scan();//摄像头检测是否有障碍物
				FS_DTU_Task();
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
        Cloud_Task();
        delay_ms(1);
    }
}

#ifndef __PARAM_H
#define __PARAM_H

#include "Type_def.h"
#include "Debug.h"

extern u8 g_interlock_enabled;

/* 首启/校验失败默认值（按实际行程改，首次保存后覆盖） */
#define DEFAULT_LIM_UP   90.0f
#define DEFAULT_LIM_DN    0.1f
#define DEFAULT_SLOW_SPD  30     /* 上/下缓行速度默认 (Hz) */
#define DEFAULT_SLOW_DIST 20     /* 上/下缓行距离默认 (cm) */
#define DEFAULT_RUN_SPD   60     /* 整体运行速度默认 (Hz) */
#define DEFAULT_LIM_CAL_SPD  40    /* 限位模式行程标定速度默认 (Hz) */
#define DEFAULT_DOOR_HEIGHT_CM  300   /* 门高默认值 (cm) */

#define CONTROL_ENCODER  0 /* 出厂选择编码器模式 */ 
#define CONTROL_LIMIT    1 /*出厂选择限位开关模式*/

extern u8 g_control_mode;/*上电根据标志位来进入限位开模式还是编码器模式*/
extern u8 g_boot_flag;	 /* 为0表示没有选择模式 第一次上电会进入模式选择*/
extern u8 g_motor_rev;   /* 1=电机反向安装(左装) 0=正向(右装) */
extern u8 g_enc_lim_up_set; /* 1=编码器上限位角度已设过（持久化） */
extern u8 g_enc_lim_dn_set; /* 1=编码器下限位角度已设过（持久化） */
extern u8 g_license_unlocked; /* 1=允许运行，0=锁定 */

extern float g_lim_up;    /* 上限位角度（连续角 0~360） */
extern float g_lim_dn;    /* 下限位角度 */
extern u8 g_slow_up_spd;  /* 上缓行速度 (Hz) */
extern u8 g_slow_dn_spd;  /* 下缓行速度 (Hz) */
extern u8 g_slow_up_dist; /* 上缓行距离 (cm) */
extern u8 g_slow_dn_dist; /* 下缓行距离 (cm) */
extern u8 g_run_spd;      /* 整体运行速度 (Hz) */
extern u16 g_door_height_cm;   /* 门高 (cm) */

extern u16 g_limit_door_height_cm; //限位开关模式下门高
extern u16 g_limit_slow_up_cm;		 //限位开关模式下上缓行距离
extern u16 g_limit_slow_dn_cm;		 //限位开关模式下下缓行距离
extern u8  g_limit_run_spd;				 //限位开关模式下运行速度
extern u8  g_limit_slow_up_spd;		 //限位开关模式下上缓行速度
extern u8  g_limit_slow_dn_spd;    //限位开关模式下下缓行速度
extern u8  g_limit_cal_spd;   //限位开关模式行程标定速度 (Hz)

extern u16 g_limit_slow_up_ratio;   //上缓行比例 0~1000（千分比）
extern u16 g_limit_slow_dn_ratio;   //下缓行比例 0~1000（千分比）
extern u32 g_limit_slow_up_total_ms;//上缓行记忆总运行时间(ms)
extern u32 g_limit_slow_dn_total_ms;//下缓行记忆总运行时间(ms)
extern u8  g_limit_slow_up_freq;    //上缓行记忆时运行频率
extern u8  g_limit_slow_dn_freq;    //下缓行记忆时运行频率

void Param_Load(void);    /* 上电调用：读 EEPROM，校验失败用默认值 */
void Param_Save(void);    /* 保存到 EEPROM（擦扇区+写） */
void Param_NormalizeLimits(void); /* 限位角避开 0/360 边界值 */

/* 显示角度换算：反向安装(左装)时 360-raw 镜像，屏幕统一"上行角度增大"。仅显示用 */
float Param_AngleView(float raw);


/* 编码器模式上下限位是否都已设过（未标定禁止 Work 启动） */
u8 Param_LimCalibrated(void);

void Param_SetMotorDir(u8 rev);

/**
 * @brief  查询是否允许启动
 * @return 1=允许，0=锁定
 */
u8 Param_LicenseUnlocked(void);

/**
 * @brief  设置许可状态并保存 EEPROM
 */
void Param_SetLicenseUnlocked(u8 unlocked);

#endif

#ifndef __WTN6170_H
#define __WTN6170_H

#include "Config.h"
#include "STC8G_H_GPIO.h"
#include "STC8G_H_Delay.h"

#define WTN_CLK_PORT    GPIO_P0
#define WTN_CLK_PIN     GPIO_Pin_1
#define WTN_DATA_PORT   GPIO_P0
#define WTN_DATA_PIN    GPIO_Pin_0

typedef enum {
    VOICE_SILENCE          = 0x00, /* 20ms静音 */
    VOICE_OPEN_DOOR        = 0x01, /* 开门 */
    VOICE_CLOSE_DOOR       = 0x02, /* 关门 */
    VOICE_STOP             = 0x03, /* 停止 */
    VOICE_LOCK             = 0x04, /* 锁键 */
    VOICE_ENTER_DEBUG      = 0x05, /* 进入调试 */
    VOICE_EXIT_DEBUG       = 0x06, /* 退出调试 */
    VOICE_SPEED            = 0x07, /* 速度 */
    VOICE_DISTANCE         = 0x08, /* 距离 */
    VOICE_NUM_1            = 0x09, /* 1 */
    VOICE_NUM_2            = 0x0A, /* 2 */
    VOICE_NUM_3            = 0x0B, /* 3 */
    VOICE_NUM_4            = 0x0C, /* 4 */
    VOICE_NUM_5            = 0x0D, /* 5 */
    VOICE_NUM_6            = 0x0E, /* 6 */
    VOICE_NUM_7            = 0x0F, /* 7 */
    VOICE_NUM_8            = 0x10, /* 8 */
    VOICE_NUM_9            = 0x11, /* 9 */
    VOICE_SWITCH_DIR       = 0x12, /* 切换方向 */
    VOICE_FORWARD          = 0x13, /* 正转 */
    VOICE_REVERSE          = 0x14, /* 反转 */
    VOICE_UP_LIMIT_ADJ     = 0x15, /* 上限位调节 */
    VOICE_DOWN_LIMIT_ADJ   = 0x16, /* 下限位调节 */
    VOICE_RF_CODE_OK       = 0x17, /* 遥控改码成功 */
    VOICE_RF_LEARN_OK      = 0x18, /* 遥控学习成功 */
    VOICE_SAVE             = 0x19, /* 保存 */
    VOICE_CONFIRM          = 0x1A, /* 确定 */
    VOICE_LANG_SET         = 0x1B, /* 语言设置 */
    VOICE_CHINESE          = 0x1C, /* 中文 */
    VOICE_ENGLISH          = 0x1D, /* 英文 */
    VOICE_RF_LEARN         = 0x1E, /* 遥控学习 */
    VOICE_SLOW_DIST        = 0x1F, /* 缓行距离 */
    VOICE_SLOW_SPEED       = 0x20, /* 缓行速度 */
    VOICE_RUN_SPEED        = 0x21, /* 运行速度 */
    VOICE_UP_LIMIT_SET     = 0x22, /* 上限位设置 */
    VOICE_DOWN_LIMIT_SET   = 0x23, /* 下限位设置 */
    VOICE_RF_TYPE          = 0x24, /* 遥控类型 */
    VOICE_SINGLE_KEY       = 0x25, /* 单键 */
    VOICE_FOUR_KEY         = 0x26, /* 四键 */
    VOICE_OPEN_DOOR_EN     = 0x27, /* Open the door */
    VOICE_CLOSE_DOOR_EN    = 0x28, /* close the door */
    VOICE_STOP_EN          = 0x29, /* stop */
    VOICE_LOCK_EN          = 0x2A, /* lock */
    VOICE_ENTER_DEBUG_EN   = 0x2B, /* Enter debugging */
    VOICE_EXIT_DEBUG_EN    = 0x2C, /* Exit debugging */
    VOICE_SPEED_EN         = 0x2D, /* speed */
    VOICE_DISTANCE_EN      = 0x2E, /* distance */
    VOICE_NUM_1_EN         = 0x2F, /* one */
    VOICE_NUM_2_EN         = 0x30, /* two */
    VOICE_NUM_3_EN         = 0x31, /* three */
    VOICE_NUM_4_EN         = 0x32, /* four */
    VOICE_NUM_5_EN         = 0x33, /* five */
    VOICE_NUM_6_EN         = 0x34, /* six */
    VOICE_NUM_7_EN         = 0x35, /* seven */
    VOICE_NUM_8_EN         = 0x36, /* eight */
    VOICE_NUM_9_EN         = 0x37, /* nine */
    VOICE_SWITCH_DIR_EN    = 0x38, /* Switch direction */
    VOICE_FORWARD_EN       = 0x39, /* forward rotation */
    VOICE_REVERSE_EN       = 0x3A, /* reverse rotation */
    VOICE_UP_LIMIT_ADJ_EN  = 0x3B, /* Upper limit adjustment */
    VOICE_DOWN_LIMIT_ADJ_EN= 0x3C, /* Lower limit adjustment */
    VOICE_RF_CODE_OK_EN    = 0x3D, /* Remote control code successfully changed */
    VOICE_RF_LEARN_OK_EN   = 0x3E, /* Remote control learning successful */
    VOICE_SAVE_EN          = 0x3F, /* save */
    VOICE_CONFIRM_EN       = 0x40, /* determine */
    VOICE_LANG_SET_EN      = 0x41, /* Language settings */
    VOICE_CHINESE_EN       = 0x42, /* Chinese */
    VOICE_ENGLISH_EN       = 0x43, /* English */
    VOICE_RF_LEARN_EN      = 0x44, /* Remote control learning */
    VOICE_SLOW_DIST_EN     = 0x45, /* Slow distance */
    VOICE_SLOW_SPEED_EN    = 0x46, /* Slow speed */
    VOICE_RUN_SPEED_EN     = 0x47, /* operating speed */
    VOICE_UP_LIMIT_SET_EN  = 0x48, /* Upper limit setting */
    VOICE_DOWN_LIMIT_SET_EN= 0x49, /* Lower limit setting */
    VOICE_RF_TYPE_EN       = 0x4A, /* Remote control type */
    VOICE_SINGLE_KEY_EN    = 0x4B, /* single key */
    VOICE_FOUR_KEY_EN      = 0x4C, /* four key */
} Voice_t;

void Wtn6170_Init(void);
void Wtn6170_Play(u8 addr);
void Wtn6170_PlayLang(u8 cn_addr, u8 en_addr); /* 根据当前语言播放中文/英文语音 */

#endif
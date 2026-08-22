#ifndef __CAMERA_H
#define __CAMERA_H

#include "Config.h"
#include "STC8G_H_GPIO.h"

#define CAMERA_GPIO_PORT   GPIO_P3
#define CAMERA_PORT        P3
#define CAMERA_PIN         GPIO_Pin_5
#define CAMERA_OBSTACLE_LEVEL    1
#define CAMERA_DEBOUNCE_MS       5

typedef void (*CameraObstacleCb)(void);   /* 检测到新障碍物时回调 */

void Camera_Init(CameraObstacleCb cb);
void Camera_Scan(void);
u8   Camera_GetObstacle(void);

#endif
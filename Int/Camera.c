#include "Camera.h"

static CameraObstacleCb g_camera_cb;
static u8 g_camera_obstacle;
static u8 g_camera_level;
static u8 g_camera_cnt;

static u8 Camera_ReadLevel(void)
{
    return (CAMERA_PORT & CAMERA_PIN) ? 1 : 0;
}

void Camera_Init(CameraObstacleCb cb)
{
    GPIO_InitTypeDef gpio;

    g_camera_cb      = cb;
    g_camera_obstacle = 0;
    g_camera_level    = 0;
    g_camera_cnt      = 0;

    gpio.Mode = GPIO_HighZ;
    gpio.Pin  = CAMERA_PIN;
    GPIO_Inilize(CAMERA_GPIO_PORT, &gpio);

    g_camera_level    = Camera_ReadLevel();
    g_camera_obstacle = (g_camera_level == CAMERA_OBSTACLE_LEVEL) ? 1 : 0;
}

void Camera_Scan(void)
{
    u8 level = Camera_ReadLevel();

    if (level != g_camera_level)
    {
        g_camera_level = level;
        g_camera_cnt   = 0;
        return;
    }

    if (g_camera_cnt < CAMERA_DEBOUNCE_MS)
        g_camera_cnt++;

    if (g_camera_cnt < CAMERA_DEBOUNCE_MS)
        return;

    if (level == CAMERA_OBSTACLE_LEVEL)
    {
        if (!g_camera_obstacle)
        {
            g_camera_obstacle = 1;
            if (g_camera_cb)
                g_camera_cb();
        }
    }
    else
    {
        g_camera_obstacle = 0;
    }
}

u8 Camera_GetObstacle(void)
{
    return g_camera_obstacle;
}
/**
 * @file    EmergencyStop.h
 * @brief   Emergency stop input and latch interface.
 */

#ifndef __EMERGENCY_STOP_H
#define __EMERGENCY_STOP_H

#include "Type_def.h"

/**
 * @brief Initialize P1.3 as an active-low emergency stop input.
 */
void EmergencyStop_Init(void);

/**
 * @brief Poll the emergency stop input from the 1ms timer interrupt.
 */
void EmergencyStop_Poll1ms(void);

/**
 * @brief Check whether an emergency stop is latched.
 */
u8 EmergencyStop_IsLatched(void);

/**
 * @brief Check whether the emergency stop input is currently active.
 */
u8 EmergencyStop_IsInputActive(void);

/**
 * @brief Check whether the local confirm key is physically held.
 */
u8 EmergencyStop_IsConfirmHeld(void);

/**
 * @brief Clear the emergency stop latch after a local reset.
 */
void EmergencyStop_ClearLatch(void);

#endif

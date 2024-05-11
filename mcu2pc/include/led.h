/*
 * led.h
 *
 *  Created on: Jan 25, 2021
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
 */

#ifndef LED_H_
#define LED_H_

#ifdef __cplusplus
extern "C" {
#endif

// Read the status of LED #index.
// 0: Off
// 1: On
// -1: Failure (usually invalid index).
extern int led_status(unsigned int index);

// Set the status of LED #index to status (0: Off, 1 (non-zero): On)
// Return 0 on success and -1 on failure (usually invalid index).
extern int led_control(unsigned int index, int status);

#ifdef __cplusplus
}
#endif

#endif /* LED_H_ */

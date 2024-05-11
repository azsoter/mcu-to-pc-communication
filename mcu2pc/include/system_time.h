/*
 * system_time.h
 *
 *  Created on: Nov 12, 2023
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2024. All rights reserved.
 */

#ifndef SYSTEM_TIME_H_
#define SYSTEM_TIME_H_

#ifdef __cplusplus
extern "C" {
#endif
#include <stdint.h>
#include <os_sys.h>

// System time is number of milliseconds since the same epoch as the Un*x time.
typedef int64_t system_time_t;

// Read the system time
extern system_time_t get_system_time(void);

// Set the system time.
extern void set_system_time(system_time_t t);

// This needs to be called for every OS time tick.
extern void system_time_tick(void);

// Convert time to a human readable form.
extern char *format_time(system_time_t t, char *buffer);

// If the system has a working Real TIme Clock.
#if defined(INCLUDE_RTC)

// Read the Real Time Clock and return the result converted to system time.
extern system_time_t get_rtc_time(void);

// Set the RTC.
extern int set_rtc_time(system_time_t t);

// This is experimental, runs a calibration step on the RTC.
// Perhaps ignore it for now?
extern void rtc_calibration_step(void);

// Initialize the RTC read/write system (this is a software init, not the same as initializing the RTC hardware).
extern int rtc_init(void);

#endif

#ifdef __cplusplus
}
#endif
#endif /* SYSTEM_TIME_H_ */

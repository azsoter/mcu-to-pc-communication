/*
* system_time.h
*
*  Created on: Nov 12, 2023
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2024-2025.
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to deal
* in the Software without restriction, including without limitation the rights
* to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
* copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
* OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
* THE SOFTWARE.
*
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

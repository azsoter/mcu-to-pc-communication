/*
* system_time.c
*
*  Created on: Nov 12, 2023
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2023-2024.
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

#include <time.h>
#include <string.h>
#include <os_sys.h>
#include <system_time.h>

static system_time_t zero_time = 0;
static volatile uint64_t system_tick_count;

// Just call this at every tick of the system clock.
void system_time_tick(void)
{
	system_tick_count++;
}

system_time_t get_system_time(void)
{
	uint64_t tick_count;
	int64_t milliseconds;
	OS_SYS_DECLARE_CRITICAL_STATE();

	OS_SYS_CRITICAL_ENTER();
		tick_count = system_tick_count;
	OS_SYS_CRITICAL_EXIT();

	milliseconds = (int64_t)OS_SYS_TICKS_TO_MS(tick_count);
	return zero_time + milliseconds;
}

void set_system_time(system_time_t t)
{
	OS_SYS_DECLARE_CRITICAL_STATE();

	OS_SYS_CRITICAL_ENTER();
		zero_time = t;
		system_tick_count = 0;
	OS_SYS_CRITICAL_EXIT();
}

char *format_time(system_time_t t, char *buffer)
{
	int len;
	time_t time;
	struct tm tmp;

	time = (time_t)(t / 1000); // t is in milliseconds.
	gmtime_r(&time, &tmp);
	// strftime(buffer, 128, "%FT%TZ", &tmp); // Something like this could be a viable option?
	asctime_r(&tmp, buffer);
	len = strlen(buffer);
	if ('\n' == buffer[len-1])
	{
		buffer[len-1] = 0;
	}
	strcat(buffer, " UTC");

	return buffer;
}

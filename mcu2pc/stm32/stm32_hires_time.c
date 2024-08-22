/*
* hires_time.c
*
*  Created on: Nov 8, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2023.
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

#include "stm32f7xx_hal.h"
#include <stdint.h>
#include <os_sys.h>
#include <hires_time.h>
#include <printing.h>

uint64_t HiresTime(void)
{
	uint32_t full;
	uint32_t current;
	uint32_t csr;
	uint32_t hal_time;
	OS_SYS_DECLARE_CRITICAL_STATE();

	full = SysTick->LOAD;
	OS_SYS_CRITICAL_ENTER();
	csr = SysTick->CTRL; // First read.
	current = SysTick->VAL;
	hal_time = HAL_GetTick();
	csr = SysTick->CTRL; // Second read.
	if (csr & SysTick_CTRL_COUNTFLAG_Msk)
	{
		current = SysTick->VAL;
		hal_time += 1;
	}
	OS_SYS_CRITICAL_EXIT();
	// PRINTF("full = 0x%08x current = 0x%08x (full - current) = 0x%08x\r\n", full, current, full - current);
	return (((uint64_t)hal_time) << 32) + ((((uint64_t)(full - current)) << 32) / (full + 1));
}

uint64_t HiresToMicroseconds(uint64_t ht)
{
	uint64_t micros_int;
	uint64_t frac;

	micros_int = 1000 * (uint64_t)(HIRES_TIME_INT(ht));
	frac = (uint64_t)(HIRES_TIME_FRAC(ht));
	frac = (1000 * frac) >> 32;
	return micros_int + frac;
}

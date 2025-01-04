/*
* calculate_crc.c
*
*  Created on: Sep 20, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2025.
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

#include <stdint.h>
#include <crc.h>
#include <os_sys.h>
#include <calculate_crc.h>

#if defined(CONFIG_USE_HW_CRC)

OS_SYS_Semaphore crcLock;

uint32_t calculate_crc(const void *buffer, int byte_count)
{
	uint32_t crc;
	OS_SYS_GETSEMAPHORE(crcLock, OS_SYS_TIMEOUT_FOREVER);
		// Here we override the const qualifier because the HAL function call expects its parameter without 'const'.
		// This is cheating but the HAL routine's signature is really incorrect.
		crc = HAL_CRC_Calculate(&hcrc, (void *)buffer, byte_count);
	OS_SYS_POSTSEMAPHORE(crcLock);
	return ~crc;
}

int CalculateCrcInit(void)
{
	OS_SYS_CREATESEMAPHORE(crcLock, 1);
	return 0;
}

#endif

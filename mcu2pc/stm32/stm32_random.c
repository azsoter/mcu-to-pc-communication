/*
* random.c
*
*  Created on: Nov 13, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2024.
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

#include <os_sys.h>
#include <stm32/random.h>
#include <rng.h>
#include <stdlib.h>

OS_SYS_Semaphore rng_lock;

uint32_t random32(void)
{
	uint32_t random_number;

	OS_SYS_GETSEMAPHORE(rng_lock, OS_SYS_TIMEOUT_FOREVER);
	if (HAL_OK != HAL_RNG_GenerateRandomNumber(&hrng, &random_number))
	{
		// Hardware random number generation has failed, fall back to a software pseudorandom number.
		random_number = (uint32_t)rand();
	}
	OS_SYS_POSTSEMAPHORE(rng_lock);
	return random_number;
}

int random_init(void)
{
	OS_SYS_CREATESEMAPHORE(rng_lock, 1);
	return 0;
}

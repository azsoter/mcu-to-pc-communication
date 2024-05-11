/*
 * random.c
 *
 *  Created on: Nov 13, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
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

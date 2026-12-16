/*
* background_worker.c
*
*  Created on: Dec 15, 2026
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2026.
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

#include <string.h>
#include <os_sys.h>
#include <background_worker.h>
#include <api_error.h>
#include <calculate_crc.h>

#define BACKGROUND_CHORE_QUEUE_SIZE 4
static background_chore_t *chore_buffers[BACKGROUND_CHORE_QUEUE_SIZE];

OS_SYS_Queue background_chore_queue;

void background_worker_init(void)
{
	OS_SYS_CREATE_QUEUE(background_chore_queue, chore_buffers, BACKGROUND_CHORE_QUEUE_SIZE);
}

void background_worker_loop(void *p)
{
	void *pv;
	background_chore_t *pchore;
	background_worker_init();

	while(1)
	{
		if (0 == OS_SYS_DEQUEUE(background_chore_queue, &pv, OS_SYS_TIMEOUT_FOREVER))
		{
			if (0 != pv)
			{
				pchore = (background_chore_t *)pv;
				switch(pchore->chore_type)
				{
					case BACKGROUND_CHORE_CRC:
						pchore->result = calculate_crc(pchore->data, (int)(pchore->data_length));
					break;

					default:
						pchore->chore_type = BACKGROUND_CHORE_NONE;
					break;
				}
				pchore->busy = 0;
				OS_SYS_POSTSEMAPHORE(pchore->done);
			}
		}
	}
}

int initialize_background_chore(background_chore_t *chore)
{
	if (0 == chore)
	{
		return API_EFAULT;
	}

	memset(chore, 0, sizeof(background_chore_t));

	return OS_SYS_CREATESEMAPHORE(chore->done, 0);
}

int start_background_crc_calculation(background_chore_t *chore, void *data, size_t length, OS_SYS_Time timeout)
{
	int res;

	if ((0 == chore) || (0 == data))
	{
		return API_EFAULT;
	}

	if (0 != chore->busy)
	{
		return API_EBUSY;
	}

	chore->chore_type = BACKGROUND_CHORE_NONE;
	// OS_SYS_CREATESEMAPHORE(chore->done, 0);
	res = OS_SYS_RESETSEMAPHORE(chore->done);
	if (0 != res)
	{
		return res;
	}

	chore->data = data;
	chore->data_length = length;
	chore->chore_type = BACKGROUND_CHORE_CRC;
	chore->busy = 1;
	return OS_SYS_ENQUEUE(background_chore_queue, chore, timeout);
}

extern int retrieve_crc_calculation_result(background_chore_t *chore, uint32_t *crc, OS_SYS_Time timeout)
{
	int res;

	if ((0 == chore) || (0 == crc))
	{
		return API_EFAULT;
	}

	res = OS_SYS_GETSEMAPHORE(chore->done, timeout);

	if (0 != res)
	{
		return res;
	}

	if (BACKGROUND_CHORE_CRC != chore->chore_type)
	{
		return API_EINVAL;
	}

	*crc = chore->result;

	return 0;
}


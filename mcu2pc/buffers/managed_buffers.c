/*
* managed_buffers.c
*
*  Created on: Oct 17, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2021-2024.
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

#include <managed_buffers.h>
#include <os_sys.h>

OS_SYS_Queue EmptyBuffersQueue;

DATA_ALIGN(uint8_t managed_buffer_pool[MANAGED_BUFFERS_COUNT][MANAGED_BUFFER_SIZE], MANAGED_BUFFER_ALIGNMENT);
DATA_ALIGN4(buffer_header_t managed_buffer_headers[MANAGED_BUFFERS_COUNT]);
DATA_ALIGN4(void *empty_pool_buffers[MANAGED_BUFFERS_COUNT]);

buffer_header_t *DequeueBuffer(OS_SYS_Queue *pq, OS_SYS_Time timeout)
{
	int res;
	void *mb;

	res = OS_SYS_DEQUEUE(*pq, &mb, timeout);

	if (OS_SYS_RESULT_OK == res)
	{
		return (buffer_header_t *)mb;
	}
	return 0;
}

int EnqueueBuffer(OS_SYS_Queue *pq, buffer_header_t *buffer, OS_SYS_Time timeout)
{
	return OS_SYS_ENQUEUE(*pq, buffer, timeout);
}

void ResetBuffer(buffer_header_t *mb)
{
	OS_SYS_ASSERT(0 != mb);

	mb->data = mb->buffer;
	mb->data_length = 0;
	mb->user_tag = 0;
	mb->busy = 0;
}

buffer_header_t *GetPooledBuffer(OS_SYS_Time timeout)
{
	buffer_header_t *mb =  DequeueBuffer(&EmptyBuffersQueue, timeout);
	if (0 != mb)
	{
		mb->busy = 1;
	}
	return mb;
}

int ReleasePooledBuffer(buffer_header_t *mb, OS_SYS_Time timeout)
{
	OS_SYS_ASSERT(0 != mb);

	if (MANAGED_BUFFER_TAG_POOLED == mb->tag)
	{
		ResetBuffer(mb);
		return EnqueueBuffer(&EmptyBuffersQueue, mb, timeout);
	}
	return -1; // Cannot release a buffer that is not in the pool.
}

void InializeManagedBuffer(buffer_header_t *mb, void *buffer, uint32_t length, uint8_t tag)
{
	mb->buffer = buffer;
	mb->data = buffer;
	mb->full_length = length;
	mb->data_length = 0;
	mb->tag = tag;
	mb->busy = 0;
}

int ManagedBuffersInit(void)
{
	int i;

	OS_SYS_CREATE_QUEUE(EmptyBuffersQueue, empty_pool_buffers, MANAGED_BUFFERS_COUNT);

	for (i = 0; i < MANAGED_BUFFERS_COUNT; i++)
	{
		InializeManagedBuffer(&(managed_buffer_headers[i]), managed_buffer_pool[i], MANAGED_BUFFER_SIZE, MANAGED_BUFFER_TAG_POOLED);
		EnqueueBuffer(&EmptyBuffersQueue, &managed_buffer_headers[i], OS_SYS_TIMEOUT_NO_WAIT);
	}
	return 0;
}


/*
* managed_buffers.h
*
*  Created on: Oct 16, 2020
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2021-2026.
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

#ifndef MANAGED_BUFFERS_H_
#define MANAGED_BUFFERS_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <os_sys.h>

struct buffer_header
{
	uint32_t full_length;
	uint32_t data_length;
	uint8_t *buffer;
	uint8_t *data;
	uint8_t tag;
	uint8_t user_tag;
	int8_t busy;
};
typedef struct buffer_header buffer_header_t;

#define MANAGED_BUFFER_TAG_POOLED		0x01
#define MANAGED_BUFFER_TAG_SPECIAL		0x02
#define MANAGED_BUFFER_TAG_NETWORK_TX	0x04

extern void ResetBuffer(buffer_header_t *mb);
extern buffer_header_t *GetPooledBuffer(OS_SYS_Time timeout);
extern int ReleasePooledBuffer(buffer_header_t *mb, OS_SYS_Time timeout);

extern int EnqueueBuffer(OS_SYS_Queue *pq, buffer_header_t *mb, OS_SYS_Time timeout);
extern buffer_header_t *DequeueBuffer(OS_SYS_Queue *pq, OS_SYS_Time timeout);

extern void InializeManagedBuffer(buffer_header_t *mb, void *buffer, uint32_t length, uint8_t tag);
extern int ManagedBuffersInit(void);

#ifdef __cplusplus
}
#endif

#endif /* MANAGED_BUFFERS_H_ */

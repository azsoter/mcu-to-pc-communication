/*
* tl_xmit_buffer.c
*
*  Created on: Dec 7, 2020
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

#include <network_config.h>
#include <os_sys.h>

DATA_ALIGN4(uint8_t tcp_transmitter_scratch_buffer[ETHERNET_BUFFER_SIZE]);
OS_SYS_Semaphore tcpTransmitBufferLock;

// These just lock the only buffer allocated.
// But they could be redesigned to handle multiple buffers while the dependent code would not need to change.

uint8_t *get_tl_transmit_buffer(void)
{
	OS_SYS_GETSEMAPHORE(tcpTransmitBufferLock, RTOS_TIMEOUT_FOREVER);
	return tcp_transmitter_scratch_buffer;
}

void release_tl_transmit_buffer(uint8_t *buffer)
{
	OS_SYS_ASSERT(tcp_transmitter_scratch_buffer == buffer);
	OS_SYS_POSTSEMAPHORE(tcpTransmitBufferLock);
}

int tl_xmit_buffer_init(void)
{
	OS_SYS_CREATESEMAPHORE(tcpTransmitBufferLock, 1);
	return 0;
}

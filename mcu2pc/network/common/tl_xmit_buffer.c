/*
 * tl_xmit_buffer.c
 *
 *  Created on: Dec 7, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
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

/*
* loopback_interface.c
*
*  Created on: Feb 17, 2021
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

#include <string.h>
#include <network_config.h>
#include <network.h>
#include <network_interfaces.h>
#include <printing.h>

network_interface_t LoopBackInterface;

// #define DEBUG_LOOPBACK
// #define DEBUG_LOOPBACK_INCOMING

#if (NETWORK_NUMBER_OF_LOOPBACK_BUFFERS < 2)
#error Loopback interface needs at least 2 buffer slots.
#endif

static OS_SYS_Queue LoopbackBuffersQueue;
static void *loopback_buffers[NETWORK_NUMBER_OF_LOOPBACK_BUFFERS];

int LoopbackProcessIncoming(buffer_header_t **incoming_mb, buffer_header_t *out_mb)
{
	int res;
	int max_out_len;
	buffer_header_t *mb;
	network_packet_info_t np = { 0 };

	if (0 == incoming_mb)
	{
		return -1;
	}

	mb = *incoming_mb;

	if (0 == mb)
	{
		return -1;
	}

#if 1 ||defined(DEBUG_LOOPBACK_INCOMING)
	PRINTF("%s(mb = %p, out_mb = %p) user_tag = %u data=%p data_length=%u\r\n", __FUNCTION__, mb, out_mb, mb->user_tag, mb->data, mb->data_length);
	// HEXDUMP(mb->data, mb->data_length);
#endif

	np.net    = &LoopBackInterface;
	np.buffer = mb->data;
	np.length = mb->data_length;
	np.incoming_mb = mb;
	np.is_unicast = 1;

	max_out_len = LoopBackInterface.net_mtu;

	if (max_out_len > out_mb->full_length)
	{
		max_out_len = out_mb->full_length;
	}

	switch(mb->user_tag)
	{
		case 4:
#if defined(NETWORK_IPV4_SUPPORTED)
			np.type = ETHERTYPE_IP;
			np.is_ipv6 = 0;
			res = process_ipv4(&np, (ip4_header_t *)(mb->data), mb->data_length, out_mb->data, max_out_len);
#else
			res = -1;
#endif
			break;

		case 6:
#if defined(NETWORK_IPV6_SUPPORTED)
			np.type = ETHERTYPE_IPV6;
			np.is_ipv6 = 1;
			res = process_ipv6(&np, (ip6_header_t *)(mb->data), mb->data_length, out_mb->data, max_out_len);
#else
			res = -1;
#endif
			break;

		default:
			res = -1;
			break;
	}

#if defined(DEBUG_LOOPBACK)
	PRINTF("%s() res = %d\r\n", __FUNCTION__, res);
#endif

	*incoming_mb = np.incoming_mb;

	if (0 < res)
	{
		out_mb->data_length =  (uint32_t)res;
	}

	return res;
}

// It really just puts the buffer into the queue.
int LoopbackTransmitBuffer(buffer_header_t *mb, int is_ipv6, uint32_t timeout_ms)
{
	int res;
	OS_SYS_Time timeout = OS_SYS_MS_TO_TICKS(timeout_ms);

#if defined(DEBUG_LOOPBACK)
	PRINTF("%s(%p, %d)  data=%p data_length=%u\r\n", __FUNCTION__, mb, is_ipv6, mb->data, mb->data_length);
	// HEXDUMP(mb->data, mb->data_length);
#endif

	mb->user_tag = is_ipv6 ? 6 : 4;
	res = EnqueueBuffer(&LoopbackBuffersQueue, mb, timeout);

#if defined(NETWORK_NOTIFY_INCOMING_LOOPBACK_PACKET)
	if (0 == res)
	{
		NETWORK_NOTIFY_INCOMING_LOOPBACK_PACKET();
	}
#endif

	if (0 > res)
	{
#if defined(DEBUG_LOOPBACK)
	PRINTF("%s() failed to enqueueu outpgoing packet res = %d\r\n", __FUNCTION__, res);
#endif
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		return ETHERNET_RESULT_NO_BUFFER;	// Indication that we have failed because the transmitter is full.
	}

	return 0;
}

// Copy the data into a buffer and then put that into the queue.
int LoopbackTransmitData(const uint8_t *data, uint16_t length, int is_ipv6, uint32_t timeout_ms)
{
	int res;
	buffer_header_t *mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);
	if (0 == mb) // This should never happen.
	{
		return -1;
	}

	if (mb->full_length < length)
	{
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		return -1;
	}

	mb->data = mb->buffer;
	memcpy(mb->data, data, length);
	mb->data_length = length;

	res = LoopbackTransmitBuffer(mb, is_ipv6, timeout_ms);

	return res;
}

// Timeout is a receiver timeout, we still may wait for other things longer/forever.
int LoopbackReceiver(OS_SYS_Time timeout)
{
	int res;
	int is_ipv6;
	buffer_header_t *mb;
	buffer_header_t *out_mb;

#if defined(DEBUG_LOOPBACK_INCOMING)
	PRINTF("%s(%u)\r\n", __FUNCTION__, timeout);
#endif

	mb = DequeueBuffer(&LoopbackBuffersQueue, timeout);

#if defined(DEBUG_LOOPBACK_INCOMING)
	PRINTF("%s: mb = %p\r\n", __FUNCTION__, mb);
#endif

	if (0 == mb)
	{
		return -1;
	}

	out_mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

#if defined(DEBUG_LOOPBACK_INCOMING)
	PRINTF("%s: out_mb = %p\r\n", __FUNCTION__, out_mb);
#endif

	is_ipv6 = (6 == mb->user_tag);

	res = LoopbackProcessIncoming(&mb, out_mb);

	if (0 != mb)
	{
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
	}

	if (0 < res)
	{
		LoopbackTransmitBuffer(out_mb, is_ipv6, 4);
	}
	else
	{
		ReleasePooledBuffer(out_mb, OS_SYS_TIMEOUT_FOREVER);
	}

	return 0; // This indicates the we have indeed received a packet, nothing about later processing / response.
}

void LoopbackReceiverLoop(void *p)
{
	while(1)
	{
		LoopbackReceiver(OS_SYS_TIMEOUT_FOREVER);
	}
	(void)p;
}

void LoopBackInterfaceInit(void)
{
	OS_SYS_CREATE_QUEUE(LoopbackBuffersQueue, loopback_buffers, NETWORK_NUMBER_OF_LOOPBACK_BUFFERS);

	memset(&LoopBackInterface, 0, sizeof(network_interface_t));

	LoopBackInterface.net_mtu = NETWORK_DEFAULT_MTU;

	LoopBackInterface.net_ip4_header_size = sizeof(ip4_header_t);
	LoopBackInterface.net_udp_header_size = sizeof(udp_header_t);

#if defined(NETWORK_IPV4_SUPPORTED)
	// IPv4 loopback address.
	LoopBackInterface.net_my_ip_addr = IP4_ADDRESS(127, 0, 0, 1);
	LoopBackInterface.net_netmask = IP4_ADDRESS(255, 0, 0, 0);
	LoopBackInterface.net_gateway = 0;
#endif
#if defined(NETWORK_IPV6_SUPPORTED)
	LoopBackInterface.net_ip6_header_size  = sizeof(ip6_header_t);
	LoopBackInterface.net_my_link_local_ip6_address.bytes[15] = 1; // IPv6 Loopback address is ::1.
	LoopBackInterface.net_is_ipv6_ready = 1;
	LoopBackInterface.net_ipv6_link_local_address_ready = 1;
	LoopBackInterface.net_is_ipv6_initialized = 1;
	LoopBackInterface.ipv6_last_transmit = 0;
#endif
	LoopBackInterface.net_is_link_up = 1;
	LoopBackInterface.net_is_ready = 1;
	LoopBackInterface.net_is_configured = 1;

	LoopBackInterface.net_name[0] = 'l';
	LoopBackInterface.net_name[1] = 'o';
	LoopBackInterface.net_name[2] = '\0';

	LoopBackInterface.net_hw_header_size = 0;
	LoopBackInterface.net_offload_checksum = 0xFF; // Just ignore checksums when passing data around on the same machine.
	LoopBackInterface.interface_type = NetIF_Local;
}

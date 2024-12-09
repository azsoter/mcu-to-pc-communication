/*
* ping.h
*
*  Created on: Dec 08, 2024
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2024.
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

#include <ping.h>


#if defined(CONFIG_INCLUDE_OUTGOING_PING)
#include <string.h>
#include <network.h>
#include <os_sys.h>
#include <api_error.h>
#include <managed_buffers.h>
#include <network_routing.h>
#include <ethernet.h>
#include <net_interface.h>
#include <hires_time.h>

#if defined(NETWORK_IPV6_SUPPORTED)
#include <icmpv6.h>
#endif

#include <printing.h>

#define MAX_PENDING_PINGS 4

struct ping_data
{
	ip_address_t ip;
	uint32_t delta_t_us;
	uint16_t seq_no;
	int8_t busy;
};

struct ping_data pending_pings[MAX_PENDING_PINGS];

OS_SYS_Semaphore ping_lock;

OS_SYS_Semaphore ping_reply_received[MAX_PENDING_PINGS];

void lock_ping(void)
{
	OS_SYS_GETSEMAPHORE(ping_lock, RTOS_TIMEOUT_FOREVER);
}

void unlock_ping(void)
{
	OS_SYS_POSTSEMAPHORE(ping_lock);
}

//uint16_t echo_request_id = 0;
//uint16_t echo_request_seq_no = 0;

int32_t ping(ip_address_t *ip, uint16_t seq_no, uint32_t timeout_ms)
{
	network_packet_info_t np = { 0 };
	buffer_header_t *mb;
	icmp_echo_t *echo;
	uint16_t id = 0;
	uint64_t now;
	int is_ipv6;
	int length;
	int res;

	if (0 == ip)
	{
		return API_EINVAL;
	}

	while(1)
	{
		lock_ping();
		if (!pending_pings[id].busy)
		{
			pending_pings[id].busy = 1;
			unlock_ping();
			break;
		}
		unlock_ping();

		id += 1;

		if (id >= MAX_PENDING_PINGS)
		{
			return API_EBUSY; // All resources are busy.
		}
	}

	is_ipv6 = is_ip_address_ipv6(ip);

	np.peer_ip = *ip;
	np.is_ipv6 = is_ipv6;
	res = populate_network_info_details(&np, ARP_RESPONSE_TIMEOUT_MS);

	if ((0 != res) && (0 == np.net))
	{
		pending_pings[id].busy = 0;
		return API_EHOSTUNREACH; // Failed to initialize network details, probably could not figure out the route. We cannot ping.
	}

	np.protocol = is_ipv6 ? IPv6_PROTOCOL_ICMP : IP4_PROTOCOL_ICMP;
	// np.payload_offset += sizeof(icmp_header_t);

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		pending_pings[id].busy = 0;
		return API_ENOMEM; // Could not grab a buffer to create the log message.
	}

	mb->data = mb->buffer;

	echo = (icmp_echo_t *)(mb->data + np.payload_offset);

	echo->code = 0;

#if defined(NETWORK_IPV6_SUPPORTED)
	echo->type = is_ipv6 ? ICMPv6_TYPE_ECHO_REQUEST : ICMP_TYPE_ECHO_REQUEST;
#else
	echo->type = ICMP_TYPE_ECHO_REQUEST;
#endif

	echo->identifier = htons(id);
	pending_pings[id].ip = *ip;
	pending_pings[id].seq_no = seq_no;
	pending_pings[id].delta_t_us = ~0;

	// echo_request_seq_no += 1;
	echo->sequence_number = htons(seq_no);

	length = sizeof(icmp_echo_t);

#if 0
	t =  OS_SYS_GET_TIME_TICKS();
	t32 = OS_SYS_TICKS_TO_MS(t);
	*((uint32_t *)(echo + 1)) = htonl(t32);
#else
	now = HiresTime();
	memcpy(echo + 1, &now, sizeof(now));
#endif
	length += sizeof(now);

	echo->checksum = 0;

	if (is_ipv6)
	{
#if defined(NETWORK_IPV6_SUPPORTED)
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
		if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV6 & np.net->net_offload_checksum))
		{
			set_icmpv6_checksum(&np, (icmpv6_header_t *)echo, length);
		}
#endif
		length += create_ip6_header_with_parameters(&np, (ip6_header_t *)(mb->buffer + np.net->net_hw_header_size), length, 64);
#else
		// This should never happen.
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		pending_pings[id].busy = 0;
		return API_EPROTONOSUPPORT;
#endif
	}
	else
	{
#if defined(NETWORK_IPV4_SUPPORTED)
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
		if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV4 & np.net->net_offload_checksum))
		{
			set_icmp_checksum((icmp_header_t *)echo, length);
		}
#endif
		length += create_ip4_header(&np, (ip4_header_t *)(mb->buffer + np.net->net_hw_header_size), np.net->net_ip4_header_size + length);
#else
		// This should never happen.
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		pending_pings[id].busy = 0;
		return API_EPROTONOSUPPORT;
#endif
	}

	length += NetInterface_AddHardwareHeaders(&np, mb->buffer, 0);
	mb->data_length = length;

	OS_SYS_RESETSEMAPHORE(ping_reply_received[id]);

	res = NetInterface_Transmit_Buffer(&np, mb,  ETHERNET_BUFFER_FULL_RETRIES);

	if (0 <= res)
	{
		res = OS_SYS_GETSEMAPHORE(ping_reply_received[id], OS_SYS_MS_TO_TICKS(timeout_ms));
		//PRINTF("ping sem returned = %d\r\n", res);
		if ((0 > res) || ((~0) == pending_pings[id].delta_t_us))
		{
			res = API_ETIMEDOUT;
		}
		else
		{
			res = pending_pings[id].delta_t_us;
		}
	}
	else
	{
		res = API_ETIMEDOUT;
	}

	pending_pings[id].busy = 0;
	return res;

}

void handle_incoming_echo_reply(network_packet_info_t *np, icmp_header_t *icmph)
{
	uint16_t id;
	// OS_SYS_Time t = OS_SYS_GET_TIME_TICKS();
	icmp_echo_t *echo = (icmp_echo_t *)icmph;
	uint64_t now, t0, dt;

	id = ntohs(echo->identifier);
	if (id < MAX_PENDING_PINGS)
	{
		now = HiresTime();
		lock_ping();
			if (pending_pings[id].busy && IP_EQ(np->peer_ip, pending_pings[id].ip) && (pending_pings[id].seq_no == ntohs(echo->sequence_number)))
			{
				// PUTS("Recording details.\r\n");
				memcpy(&t0, echo + 1, sizeof(t0));
				//t0 = *((uint32_t *)(echo + 1));
				dt = now - t0;
				pending_pings[id].delta_t_us = (uint32_t)HiresToMicroseconds(dt);
				OS_SYS_POSTSEMAPHORE(ping_reply_received[id]);
			}
		unlock_ping();
	}

	PRINTF("Echo Reply ID: %u seq_no: %u.\r\n", id, ntohs(echo->sequence_number));
}

int ping_init(void)
{
	int i;
	OS_SYS_CREATESEMAPHORE(ping_lock, 1);
	for (i = 0; i < MAX_PENDING_PINGS; i++)
	{
		OS_SYS_CREATESEMAPHORE(ping_reply_received[i], 0);
	}
	return 0;
}
#endif // CONFIG_INCLUDE_OUTGOING_PING

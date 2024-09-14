/*
* dns.c
*
*  Created on: Sep 12, 2024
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
#include <network_config.h>

#if defined(NETWORK_DNS_SUPPORT)
#include <string.h>
#include <os_sys.h>
#include <managed_buffers.h>
#include <network.h>
#include <network_routing.h>
#include <net_interface.h>
#include <dns.h>
#include <dns_internal.h>

#include <printing.h>

dns_server_entry_t dns_servers[NETWORK_MAX_DNS_SERVERS];

OS_SYS_Semaphore dns_server_database_lock;

void lock_dns_list(void)
{
	OS_SYS_GETSEMAPHORE(dns_server_database_lock, RTOS_TIMEOUT_FOREVER);
}

void unlock_dns_list(void)
{
	OS_SYS_POSTSEMAPHORE(dns_server_database_lock);
}

// Add a DNS server to the list of DNS servers.
// Servers are specified by their IP address.
// A network interface is provides since some addresses (e.g. IPv6 Link-local) are only accessible over a certain interface,
// so there is no point trying to send queries over some other interface.
// Lifetime is in seconds. 0 Means already expired. All ones (0xFFFFFFFF) means never expire.
//
int record_dns_server_unlocked(const ip_address_t *ip, uint32_t lifetime, const network_interface_t *net)
{
	int i;
	int empty_slot = -1;
	OS_SYS_Time	now, delta;

	now = OS_SYS_GET_TIME_TICKS();

	for (i = 0; i < (NETWORK_MAX_DNS_SERVERS); i++)
	{
		if (IP_EQ(*ip, dns_servers[i].ip)) // Found the server IP address on the list, try to update the entry.
		{
			if (0 == lifetime) // Trying to record a server as already expired, just delete it from the list if it was present.
			{
				memset(&(dns_servers[i]), 0, sizeof(dns_server_entry_t));
				return 0;
			}

			// Update net interface, life time and start of life time.
			dns_servers[i].net = net; // Update which network is usable to reach this name server.
			dns_servers[i].lifetime = lifetime;
			dns_servers[i].life_start = now;
			return 0;
		}
		else
		{

			if (0xFFFFFFFF != dns_servers[i].lifetime) // A lifetime of 0xFFFFFFFF means the entry never expires.
			{
				// Remove any already expired entries (potentially make room for a new one).
				delta = now - dns_servers[i].life_start;
				if (dns_servers[i].lifetime <= OS_SYS_TICKS_TO_SECONDS(delta))
				{
					memset(&(dns_servers[i]), 0, sizeof(dns_server_entry_t));
				}
			}

			// Remember if we see an empty slot.
			if (IP_EQ(dns_servers[i].ip, IP_ADDRESS_ZERO))
			{
				if (0 > empty_slot)
				{
					empty_slot = i;
				}
			}
		}
	}

	if (0 == lifetime) // We just wanted to remove an entry, but it wasn't on the list.. Just report success.
	{
		return 0;
	}

	// If we could not find the entry and there are no empty slots we cannot append.
	if (0 > empty_slot)
	{
		return -1;
	}

	// Create a new entry in the empty slot.
	dns_servers[empty_slot].ip = *ip;
	dns_servers[empty_slot].net = net;
	dns_servers[empty_slot].lifetime = lifetime;
	dns_servers[i].life_start = now;
	return 0;
}

int record_dns_server(const ip_address_t *ip, uint32_t lifetime, const network_interface_t *net)
{
	int res;

	lock_dns_list();
		res = record_dns_server_unlocked(ip, lifetime, net);
	unlock_dns_list();

	return res;
}

int retrieve_dns_server_by_index(int ix, dns_server_entry_t *entry)
{
	if ((ix < 0) || (ix >= NETWORK_MAX_DNS_SERVERS))
	{
		return 0;
	}

	lock_dns_list();
		*entry = dns_servers[ix];
	unlock_dns_list();

	if (IP_EQ((entry->ip), IP_ADDRESS_ZERO))
	{
		return -1;
	}

	return 0;
}
// ----------------------------------------------------------------------------------------------------------------------
static int dns_appendchar(buffer_header_t *mb, uint8_t  c)
{
	if (mb->data_length >= mb->full_length)
	{
		return -1;
	}

	mb->data[mb->data_length++] = c;
	return 0;
}

int build_dns_name(buffer_header_t *mb, const char *host_name, const char *end)
{
	uint8_t c;
	uint8_t *cnt = &(mb->data[mb->data_length]);

	if (0 > dns_appendchar(mb, 0))
	{
		return -1;
	}

	while(host_name < end)
	{
		c = (uint8_t)(*host_name++);

		if ('.' != c)
		{
			if (0 > dns_appendchar(mb, c))
			{
				return -1;
			}
			*cnt += 1;
		}
		else
		{
			cnt = &(mb->data[mb->data_length]);

			if (0 > dns_appendchar(mb, 0))
			{
				return -1;
			}
		}
	}

	if (0 > dns_appendchar(mb, 0))
	{
		return -1;
	}

	return 0;
}

int build_dns_hostname_resolution_request(buffer_header_t *mb, const char *hostname, const char *hostname_end)
{
	dns_header_t *h;
	uint16_t id;
	int res;

	if ((0 == mb) || (0 == hostname) || (0 == hostname_end))
	{
		return -1;
	}

	h = (dns_header_t *) &(mb->data[mb->data_length]);
	mb->data_length += sizeof(dns_header_t);
	memset(h, 0, sizeof(dns_header_t));
	id = (uint16_t)(NETWORK_RANDOM());
	h->id = htons(id);
	h->qdcount = htons(1);
	h->flags = htons(DNS_HEADER_RD);

	res = build_dns_name(mb, hostname, hostname_end);

	if (0 > res)
	{
		return -1;
	}

	if (0 > dns_appendchar(mb, (uint8_t)((DNS_RR_TYPE_A) >> 8)))
	{
		return -1;
	}

	if (0 > dns_appendchar(mb, (uint8_t)(DNS_RR_TYPE_A)))
	{
		return -1;
	}

	if (0 > dns_appendchar(mb, (uint8_t)((DNS_QCLASS_IN) >> 8)))
	{
		return -1;
	}

	if (0 > dns_appendchar(mb, (uint8_t)(DNS_QCLASS_IN)))
	{
		return -1;
	}

	return 0;
}

int send_dns_hostname_resolution_request(const ip_address_t *dns_ip, const char *hostname, const char *hostname_end)
{
	buffer_header_t *mb;
	int res;
	network_packet_info_t np = { 0 };



	if ((0 == dns_ip) || (0 == hostname) || (0 == hostname_end))
	{
		return -1;
	}

	if (hostname_end <= hostname)
	{
		return -1;
	}

	if (IP_EQ((*dns_ip), IP_ADDRESS_ZERO))
	{
			return -1; // DNS server IP is undefined.
	}

	np.peer_ip = *dns_ip;
	np.is_ipv6 = is_ip_address_ipv6(dns_ip);
	res = populate_network_info_details(&np, ARP_RESPONSE_TIMEOUT_MS);

	if (0 != res)
	{
		return -1; // Failed to initialize network details.
	}

	np.protocol = IP_PROTOCOL_UDP;
	np.our_port = 0x5588;				// **TODO** Need to pick a port more carefully.
	np.peer_port = NETWORK_DNS_PORT;

	np.payload_offset += np.net->net_udp_header_size;

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return -1; // Could not grab a buffer to create the log message.
	}

	mb->data = mb->buffer;
	mb->data_length = np.payload_offset;

	res = build_dns_hostname_resolution_request(mb, hostname, hostname_end);

	if (0 > res)
	{
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		return -1;
	}

	add_all_headers_for_udp(mb->buffer, &np, mb->data_length - np.payload_offset);

	HEXDUMP(mb->data, mb->data_length);


	res = NetInterface_Transmit_Buffer(&np, mb, ETHERNET_BUFFER_FULL_RETRIES);

	if (0 > res)
	{
		PRINTF("%s() res = %d\r\n", __FUNCTION__, res);
	}

	// ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
	return res;
}
// ----------------------------------------------------------------------------------------------------------------------
int dns_test(void)
{
	const char *hn = "jaeos.com";
	return send_dns_hostname_resolution_request(&(dns_servers[0].ip), hn, hn + strlen(hn));
}

int dns_init(void)
{
	OS_SYS_CREATESEMAPHORE(dns_server_database_lock, 1);
	memset(dns_servers, 0, sizeof(dns_servers));
	return 0;
}
#endif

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
#include <api_error.h>

#include <printing.h>

uint16_t dns_client_port = NETWORK_DNS_CLIENT_PORT;

dns_server_entry_t dns_servers[NETWORK_MAX_DNS_SERVERS];
dns_hostname_query_record_t dns_outstanding_hostname_queries[NETWORK_DNS_MAX_OUTSTANDING_REQUEST];

OS_SYS_Semaphore dns_server_database_lock;
OS_SYS_Semaphore dns_host_database_lock;

OS_SYS_Semaphore dns_query_event[NETWORK_DNS_MAX_OUTSTANDING_REQUEST];

void lock_dns_list(void)
{
	OS_SYS_GETSEMAPHORE(dns_server_database_lock, RTOS_TIMEOUT_FOREVER);
}

void unlock_dns_list(void)
{
	OS_SYS_POSTSEMAPHORE(dns_server_database_lock);
}

void lock_host_list(void)
{
	OS_SYS_GETSEMAPHORE(dns_host_database_lock, RTOS_TIMEOUT_FOREVER);
}

void unlock_host_list(void)
{
	OS_SYS_POSTSEMAPHORE(dns_host_database_lock);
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

			if (63 < *cnt) // 'Label' length is restricted to 63 characters.
			{
				return -1;
			}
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

int build_dns_hostname_resolution_request(buffer_header_t *mb, uint16_t id, uint16_t query_type, const char *hostname, const char *hostname_end)
{
	dns_header_t *h;
	int res;

	if ((0 == mb) || (0 == hostname) || (0 == hostname_end))
	{
		return -1;
	}

	h = (dns_header_t *) &(mb->data[mb->data_length]);
	mb->data_length += sizeof(dns_header_t);
	memset(h, 0, sizeof(dns_header_t));
	//id = (uint16_t)(NETWORK_RANDOM());
	h->id = htons(id);
	PRINTF("%s: ID = 0x%04x\r\n", __FUNCTION__, id);
	h->qdcount = htons(1);
	h->flags = htons(DNS_HEADER_RD);

	res = build_dns_name(mb, hostname, hostname_end);

	if (0 > res)
	{
		return -1;
	}

	// if (0 > dns_appendchar(mb, (uint8_t)((DNS_RR_TYPE_A) >> 8)))
	if (0 > dns_appendchar(mb, (uint8_t)(query_type >> 8)))
	{
		return -1;
	}

	if (0 > dns_appendchar(mb, (uint8_t)query_type))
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

int send_dns_hostname_resolution_request(const ip_address_t *dns_ip,  uint16_t id, uint16_t query_type, const char *hostname, const char *hostname_end)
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
	np.our_port = dns_client_port;
	np.peer_port = NETWORK_DNS_PORT;

	np.payload_offset += np.net->net_udp_header_size;

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return -1; // Could not grab a buffer to create the log message.
	}

	mb->data = mb->buffer;
	mb->data_length = np.payload_offset;

	res = build_dns_hostname_resolution_request(mb, id, query_type, hostname, hostname_end);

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

int dns_query_host_address(const ip_address_t *dns_ip, int ipv6_addr, const char *hostname, size_t hostname_length)
{
	static uint16_t id = 0x1234;
	uint16_t query_type;
	int i;
	int res;

	if ((0 == dns_ip) || (0 == hostname))
	{
		return API_EFAULT;
	}

	if (0 == hostname_length)
	{
		return API_EINVAL;
	}

	if ((NETWORK_DNS_MAX_HOSTNAME_LENGTH) < hostname_length)
	{
		return API_ENAMETOOLONG;
	}

	if (0 == ipv6_addr)
	{
#if defined(NETWORK_IPV4_SUPPORTED)
		query_type = DNS_RR_TYPE_A;
#else
		return API_EAFNOSUPPORT;
#endif
	}
	else
	{
#if defined(NETWORK_IPV6_SUPPORTED)
		query_type = DNS_RR_TYPE_AAAA;
#else
		return API_EAFNOSUPPORT;
#endif
	}

	res = API_EBUSY;

	lock_host_list();
		for (i = 0; i < (NETWORK_DNS_MAX_OUTSTANDING_REQUEST); i++)
		{
			if (0 == dns_outstanding_hostname_queries[i].id)
			{
				dns_outstanding_hostname_queries[i].id = ++id;
				memcpy(dns_outstanding_hostname_queries[i].hostname, hostname, hostname_length);
				dns_outstanding_hostname_queries[i].hostname[hostname_length] = 0;
				dns_outstanding_hostname_queries[i].life_start = 0;
				dns_outstanding_hostname_queries[i].lifetime = 0;
				memset(&(dns_outstanding_hostname_queries[i].ip), 0, sizeof(ip_address_t));
				OS_SYS_RESETSEMAPHORE(dns_query_event[i]);
				res = send_dns_hostname_resolution_request(dns_ip,  id, query_type, hostname, hostname + hostname_length);
				if (0 == res)
				{
					res = i;
				}
				break;
			}
		}
	unlock_host_list();

	return res;
}

static int dns_process_query_result(int ix, ip_address_t *host_ip, uint32_t query_timeout_ms)
{
	int done = 0;
	int res;

	if (0 <= res)
	{
		ix = res;
		res = OS_SYS_GETSEMAPHORE(dns_query_event[ix], OS_SYS_MS_TO_TICKS(query_timeout_ms));
		lock_host_list();
			if (OS_SYS_RESULT_OK == res)
			{
				if (!IP_EQ(dns_outstanding_hostname_queries[ix].ip, IP_ADDRESS_ZERO))
				{
					*host_ip = dns_outstanding_hostname_queries[ix].ip;
					memset(&(dns_outstanding_hostname_queries[ix]), 0, sizeof(dns_hostname_query_record_t));
					done = 1;
				}
			}
		unlock_host_list();
	}
	return done ? 0 : -1;
}

int dns_retrieve_host_address(ip_address_t *host_ip, const char *hostname, size_t hostname_length, uint32_t query_timeout_ms)
{
	int i;
	int res;

	dns_server_entry_t dns;

	for (i = 0; i < (NETWORK_MAX_DNS_SERVERS); i++)
	{
		if (0 == retrieve_dns_server_by_index(i, &dns))
		{
#if defined(NETWORK_IPV6_SUPPORTED)
			res = dns_query_host_address(&(dns.ip), 1, hostname, hostname_length);
			if (0 <= res)
			{
				if (0 == dns_process_query_result(res, host_ip, query_timeout_ms))
				{
					return 0;
				}
			}
#endif
#if defined(NETWORK_IPV4_SUPPORTED)
			res = dns_query_host_address(&(dns.ip), 0, hostname, hostname_length);
			if (0 <= res)
			{
				if (0 == dns_process_query_result(res, host_ip, query_timeout_ms))
				{
					return 0;
				}
			}
#endif
		}
	}
	return -1;
}
// ----------------------------------------------------------------------------------------------------------------------
const uint8_t *dns_skip_name(const uint8_t *p, const uint8_t *end)
{
	uint8_t c;

	if (p > end)
	{
		return p;
	}

	c = *p++;

	if (DNS_COMPRESSED_NAME_POINTER_BITS_MASK == (DNS_COMPRESSED_NAME_POINTER_BITS_MASK & c))
	{
		// Name is a pointer.
		return p + 1;
	}

	while(1)
	{
		if (0 == c)
		{
			return p;
		}

		p += c;

		if (p > end)
		{
			return p;
		}

		c = *p++;
	}
}

void dns_save_information_from_response(uint16_t id, const uint8_t *p, uint16_t byte_count, uint32_t ttl)
{
	int i;
	uint32_t ip4addr;
#if !defined(NETWORK_IPV6_SUPPORTED)
	if (4 < byte_count)
	{
		return;
	}
#endif
	lock_host_list();
		for (i = 0; i < (NETWORK_DNS_MAX_OUTSTANDING_REQUEST); i++)
		{
			if (id == dns_outstanding_hostname_queries[i].id)
			{
				if (4 == byte_count)
				{
					ip4addr = IP4_ADDRESS(p[0], p[1], p[2], p[3]);
					SET_IPv4_Addr(dns_outstanding_hostname_queries[i].ip, ip4addr);
				}
				else if (sizeof(ip_address_t) == byte_count)
				{
					memcpy(&(dns_outstanding_hostname_queries[i].ip), p, sizeof(ip_address_t));
				}
				else
				{
					memset(&(dns_outstanding_hostname_queries[i].ip), 0, sizeof(ip_address_t));
				}
				dns_outstanding_hostname_queries[i].lifetime = ttl;
				dns_outstanding_hostname_queries[i].life_start = OS_SYS_GET_TIME_TICKS();
				OS_SYS_POSTSEMAPHORE(dns_query_event[i]);
				break;
			}
		}
	unlock_host_list();
}

int ProcessIncomingDNSResponse(network_packet_info_t *np, const dns_header_t *dh, int length, uint8_t *output, int output_length)
{
	uint16_t id, flags, qdcount, ancount;
	const uint8_t *p;
	const uint8_t *end;
	uint16_t qtype, qclass, dlen;
	uint32_t ttl;
	int i;

	HEXDUMP(dh, length);
	id = ntohs(dh->id);
	flags = ntohs(dh->flags);

	PRINTF("%s: ID = 0x%04x flags = 0x%04x\r\n", __FUNCTION__, id, flags);

	if (DNS_HEADER_QR != (flags & DNS_HEADER_QR))
	{
		// Not a response.
		return -1;
	}

	if (0 != (flags & DNS_HEADER_RCODE_MASK))
	{
		// There was an error.
		return -1;
	}

	qdcount = ntohs(dh->qdcount);
	ancount = ntohs(dh->ancount);

	PRINTF("qdcount = %u ancount = %u\r\n", qdcount, ancount);

	if (0 == ancount)
	{
		// Number of answers is zero.
		// I guess the response is still considered to have been processed but we can't extract an IP address.
		return 0;
	}

	p = (const uint8_t *)(dh + 1);
	end = ((const uint8_t *)(dh)) + length;

	for (i = 0; i < qdcount; i++) // Just skip over queries.
	{
		p = dns_skip_name(p, end);
		p += 4;
	}

	for (i = 0; i < ancount; i++) // Process answers.
	{
		if (p > end)
		{
			return -1;
		}

		p = dns_skip_name(p, end);

		if (p > (end - 3))
		{
			return -1;
		}

		qtype  = (256 * p[0]) + p[1];
		qclass = (256 * p[2]) + p[3];

		PRINTF("%s: type = 0x%04x class = 0x%04x\r\n", __FUNCTION__, qtype, qclass);

		p += 4;

		if (p > (end - 5))
		{
			// We ran to the end of the packet.
			return -1;
		}

		ttl    = (0x1000000 * p[0]) + (0x10000 * p[1]) + (0x100 * p[2]) + p[3];
		dlen   = (256 * p[4]) + p[5];
		p += 6;

		PRINTF("ttl = %u dlen = %u\r\n", ttl, dlen);
		PRINTF("p = %p end = %p\r\n", p, end);

		if (DNS_QCLASS_IN != qclass)
		{
			return 0;
		}

		if (0 == ttl)
		{
			return 0;
		}

		if ((p + dlen) > end)
		{
			return 0;
		}

		switch(qtype)
		{
			case DNS_RR_TYPE_A:
				PUTS("A Record\r\n");
				HEXDUMP(p, dlen);
				dns_save_information_from_response(id, p, dlen, ttl);
				break;

			case DNS_RR_TYPE_AAAA:
				PUTS("AAAA Record\r\n");
				HEXDUMP(p, dlen);
				dns_save_information_from_response(id, p, dlen, ttl);
				break;

			case DNS_RR_TYPE_CNAME:
				PUTS("CNAME\r\n");
				break;

			default:
				break;
		}

		p += dlen;
	}

	return 0;
}
// ----------------------------------------------------------------------------------------------------------------------
int dns_test(void)
{
	int res;
	ip_address_t ip;
	//const char *hn = "jaeos.com";
	const char *hn = "google.com";
	//return send_dns_hostname_resolution_request(&(dns_servers[0].ip), DNS_RR_TYPE_A, hn, hn + strlen(hn));
	//return send_dns_hostname_resolution_request(&(dns_servers[0].ip), DNS_RR_TYPE_AAAA, hn, hn + strlen(hn));
	//return dns_query_host_address(&(dns_servers[0].ip), 0, hn, strlen(hn));
	res = dns_retrieve_host_address(&ip, hn, strlen(hn), 1000);
	if (0 == res)
	{
		print_any_ip_address(&ip, hn);
	}
	return res;
}

int dns_init(void)
{
	int i;
	OS_SYS_CREATESEMAPHORE(dns_server_database_lock, 1);
	OS_SYS_CREATESEMAPHORE(dns_host_database_lock, 1);

	for (i = 0; i < (NETWORK_DNS_MAX_OUTSTANDING_REQUEST); i++)
	{
		OS_SYS_CREATESEMAPHORE(dns_query_event[i], 0);
	}

	memset(dns_servers, 0, sizeof(dns_servers));
	memset(dns_outstanding_hostname_queries, 0, sizeof(dns_outstanding_hostname_queries));
	return 0;
}
#endif

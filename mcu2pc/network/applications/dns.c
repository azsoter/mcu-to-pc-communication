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
#include <buffer_utilities.h>
#include <network.h>
#include <network_routing.h>
#include <net_interface.h>
#include <dns.h>
#include <dns_internal.h>
#include <api_error.h>

#undef DNS_VERBOSE

#include <printing.h>

// https://datatracker.ietf.org/doc/html/rfc1035
// https://datatracker.ietf.org/doc/html/rfc1886
//
// The port number we use for the DNS client side.
// The server is always on port 53, but we may not be able to use that as an incoming port,
// so it is a variable here with the default defined in network_config.h.
uint16_t dns_client_port = NETWORK_DNS_CLIENT_PORT;

// The list of DNS servers we know about.
dns_server_entry_t dns_servers[NETWORK_MAX_DNS_SERVERS];

// Locks for the DNS server list.
OS_SYS_Semaphore dns_server_database_lock;

// Utility functions for the locks.
//
void lock_dns_list(void)
{
	OS_SYS_GETSEMAPHORE(dns_server_database_lock, RTOS_TIMEOUT_FOREVER);
}

void unlock_dns_list(void)
{
	OS_SYS_POSTSEMAPHORE(dns_server_database_lock);
}

// Mask in the bitmap representing the owners of a name server.
// It is somewhat artificial. The bit position is determined by multiplying the index of the network interface that 'owns'
// the DNS entry by two (so each interface has space for two bits) even bits represent the IPv4 connection of the interface and odd ones (+1)
// the IPv6 on the same network interface.
//
// Index -1 represents a static entry not dependent on any particular interface.
//
uint32_t dns_server_owner_mask(int netinterface_index, int is_ipv6)
{
	int bit_ix;
	if (0 > netinterface_index)
	{
		return DNS_SERVER_OWNER_STATIC;
	}

	// We are using a 32-bit bitmap and each interfaces requires two bits, so we can at most accommodate 15 interfaces (indexed 0..14).
	// The assumption is that a small embedded system has only a couple of network interfaces, so we should never overrun this limit.
	// If a system has more than 15 network interfaces something needs to change.
	if (14 < netinterface_index)
	{
		OS_SYS_ASSERT(14 >= netinterface_index); // Just assert() if supported.
		return 0;
	}

	bit_ix = 2 * netinterface_index;
	return is_ipv6 ? (1 << (bit_ix + 1)) : (1 << bit_ix);
}

// Add a DNS server to the list of DNS servers.
// Servers are specified by their IP address.
// A network interface is provides since some addresses (e.g. IPv6 Link-local) are only accessible over a certain interface,
// so there is no point trying to send queries over some other interface.
// Lifetime is in seconds. 0 Means already expired. All ones (0xFFFFFFFF) means never expire.
//
int record_dns_server_unlocked(const ip_address_t *ip, uint32_t lifetime, const network_interface_t *net, uint32_t owner_mask)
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
			dns_servers[i].owner |= owner_mask;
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
	dns_servers[empty_slot].life_start = now;
	dns_servers[empty_slot].owner = owner_mask;
	return 0;
}

// The actual API function (which locks the database first) to add (or remove) a DNS server to the list.
//
// Add a DNS server to the list of DNS servers.
// Servers are specified by their IP address.
// A network interface is provided since some addresses (e.g. IPv6 Link-local) are only accessible over a certain interface,
// so there is no point trying to send queries over some other interface.
// Lifetime is in seconds. 0 Means already expired. All ones (0xFFFFFFFF) means never expire.
//
int record_dns_server(const ip_address_t *ip, uint32_t lifetime, const network_interface_t *net)
{
	int res;
	uint32_t owner_mask;
	int is_ipv6;
	int is_ll = 0;

	if (0 == ip)
	{
		return -1;
	}

#if defined(DNS_VERBOSE)
	PRINTF("%s()\r\n", __FUNCTION__);
	print_any_ip_address(ip, "Name Server");
#endif

	is_ipv6 = is_ip_address_ipv6(ip);
	owner_mask = dns_server_owner_mask(NetInterface_IndexOf(net), is_ipv6);

	if (is_ipv6)
	{
		is_ll = is_ip_address_ipv6_link_local(ip);
	}

#if defined(DNS_VERBOSE)
	PRINTF("%s() is_ipv6 = %d is_ll=%d mask = 0x%08x\r\n", __FUNCTION__, is_ipv6, is_ll, owner_mask);
#endif

	lock_dns_list();
		res = record_dns_server_unlocked(ip, lifetime, is_ll ? net : 0, owner_mask);
	unlock_dns_list();

	return res;
}

// Remove DNS servers from the server list that were provided by an interface that is going down.
// The idea is that such servers may no longer be reachable and other interface should supply their own servers.
void dns_remove_dependents(const network_interface_t *net, int is_ipv6)
{
	int i;
	uint32_t owner_mask;

	owner_mask = dns_server_owner_mask(NetInterface_IndexOf(net), is_ipv6);

#if defined(DNS_VERBOSE)
	PRINTF("%s() mask = 0x%08x\r\n", __FUNCTION__ , owner_mask);
#endif

	for (i = 0; i < (NETWORK_MAX_DNS_SERVERS); i++)
	{
		lock_dns_list();
#if defined(DNS_VERBOSE)
			PRINTF("%s() owners = 0x%08x\r\n", __FUNCTION__, dns_servers[i].owner);
#endif

			dns_servers[i].owner &= ~owner_mask;

			if ((net == dns_servers[i].net) || (0 == dns_servers[i].owner))
			{
				memset(&(dns_servers[i]), 0, sizeof(dns_server_entry_t));
			}
		unlock_dns_list();
	}
}
// Retrieve a DNS server by index (so we can enumerate them), only retrieve valid DNS servers
// with a non-zero IP address.
//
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

// Build a query to resolve a host name and send it using the low-level UDP interface.
//
int send_dns_hostname_resolution_request(const ip_address_t *dns_ip,  uint16_t id, uint16_t query_type, const uint8_t *dns_domain_name, int name_length)
{
	buffer_header_t *mb;
	int res;
	network_packet_info_t np = { 0 };

	if ((0 == dns_ip) || (0 == dns_domain_name) || (0 >= name_length))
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
		return -1; // Could not grab a buffer.
	}

	mb->data = mb->buffer;
	mb->data_length = np.payload_offset;

	res = build_dns_hostname_resolution_request(mb, id, query_type, dns_domain_name, name_length);

	if (0 > res)
	{
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		return -1;
	}

	add_all_headers_for_udp(mb->buffer, &np, mb->data_length - np.payload_offset);

#if defined(DNS_VERBOSE)
	HEXDUMP(mb->data, mb->data_length);
#endif

	res = NetInterface_Transmit_Buffer(&np, mb, ETHERNET_BUFFER_FULL_RETRIES);

#if defined(DNS_VERBOSE)
	if (0 > res)
	{
		PRINTF("%s() res = %d\r\n", __FUNCTION__, res);
	}
#endif

	return res;
}

// Build and send a DNS query message using the previous function, but also record the query in the list of outstanding queries
// so that the host name and some parameters can be filled in when a response comes back.
//
int dns_query_host_address(const ip_address_t *dns_ip, int ipv6_addr, const char *hostname, size_t hostname_length)
{
	static uint16_t id = 0x1234;
	uint16_t query_type;
	int i;
	int res, len;

	if ((0 == dns_ip) || (0 == hostname))
	{
		return API_EFAULT;
	}

	if (0 == hostname_length)
	{
		return API_EINVAL;
	}

	if ((DNS_MAX_DOMAIN_NAME_LENGTH) <= hostname_length) // We do need an extra byte when encode a name as labels as opposed to dotted, hence the <=.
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

	dns_lock_host_list();
		for (i = 0; i < (NETWORK_DNS_MAX_OUTSTANDING_REQUEST); i++)
		{
			if (0 == dns_outstanding_hostname_queries[i].id)
			{
				id += 1;
				if ((0 == id) || (0xFFFF == id))
				{
					id += 1;
				}
				memset(&(dns_outstanding_hostname_queries[i]), 0, sizeof(dns_hostname_query_record_t));
				dns_outstanding_hostname_queries[i].id = id;
				len = dns_domain_name_to_labels(dns_outstanding_hostname_queries[i].domain_name, hostname, hostname + hostname_length);
				if (0 >= len)  // This should never happen.
				{
					res = len;
					continue;
				}
				//dns_outstanding_hostname_queries[i].life_start = 0;
				//dns_outstanding_hostname_queries[i].lifetime = 0;
				//memset(&(dns_outstanding_hostname_queries[i].ip), 0, sizeof(ip_address_t));
				dns_outstanding_hostname_queries[i].query_type = query_type;
				OS_SYS_RESETSEMAPHORE(dns_query_event[i]);
				res = send_dns_hostname_resolution_request(dns_ip,  id, query_type, dns_outstanding_hostname_queries[i].domain_name, len);
				if (0 == res)
				{
					res = i;
				}
				break;
			}
		}
	dns_unlock_host_list();

	return res;
}

int dns_retrieve_host_address_from_server(ip_address_t *host_ip, const ip_address_t *dns_ip, int ipv6_addr,
		                                  const char *hostname, size_t hostname_length, uint32_t query_timeout_ms)
{
	int res;

	res = dns_query_host_address(dns_ip, ipv6_addr, hostname, hostname_length);

	if (0 <= res)
	{
		res = dns_retrieve_query_result(res, host_ip, query_timeout_ms);
	}

	return res;
}

// Retrieve the host's IP address from DNS iterating through all the name servers if necessary.
// Prefer IPv6 addresses and use IPv4 as backup.
//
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
			res = dns_retrieve_host_address_from_server(host_ip, &(dns.ip), 1, hostname, hostname_length, query_timeout_ms);
			if (0 == res)
			{
				return res;
			}
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
			res = dns_retrieve_host_address_from_server(host_ip, &(dns.ip), 0, hostname, hostname_length, query_timeout_ms);
			if (0 == res)
			{
				return res;
			}
#endif
		}
	}
	return -1;
}

// Retrieve the host's IP address from DNS iterating through all the name servers if necessary.
// User specifies whether to retrieve an IPv4 or IPv6 address.
//
int dns_retrieve_host_IPvX_address(ip_address_t *host_ip, int ipv6_addr, const char *hostname, size_t hostname_length, uint32_t query_timeout_ms)
{
	int i;
	int res;

	dns_server_entry_t dns;

	for (i = 0; i < (NETWORK_MAX_DNS_SERVERS); i++)
	{
		if (0 == retrieve_dns_server_by_index(i, &dns))
		{
			res = dns_retrieve_host_address_from_server(host_ip, &(dns.ip), ipv6_addr, hostname, hostname_length, query_timeout_ms);
			if (0 == res)
			{
				return res;
			}
		}
	}
	return -1;
}
// ----------------------------------------------------------------------------------------------------------------------
// Get the address information out and store it in the entry matching the id in the outstanding query list.
//
void dns_save_information_from_response(uint16_t id, const uint8_t *p, uint16_t byte_count, uint32_t ttl)
{
	int i;
	uint32_t ip4addr;

#if defined(DNS_VERBOSE)
	PRINTF("%s(%u, %p, %u, %u)\r\n", __FUNCTION__, id, p, byte_count, ttl);
#endif
#if !defined(NETWORK_IPV6_SUPPORTED)
	if (4 < byte_count)
	{
		return;
	}
#endif
	dns_lock_host_list();
		for (i = 0; i < (NETWORK_DNS_MAX_OUTSTANDING_REQUEST); i++)
		{
			if (id == dns_outstanding_hostname_queries[i].id)
			{
				if ((4 == byte_count) && (DNS_RR_TYPE_A == dns_outstanding_hostname_queries[i].query_type)) // An IPv4 address.
				{
					ip4addr = IP4_ADDRESS(p[0], p[1], p[2], p[3]);
					SET_IPv4_Addr(dns_outstanding_hostname_queries[i].ip, ip4addr);
				}
#if defined(NETWORK_IPV6_SUPPORTED)
				// This really only works for an IPv6 address, but we have already filtered out IPv4.
				else if ((sizeof(ip_address_t) == byte_count) && (DNS_RR_TYPE_AAAA == dns_outstanding_hostname_queries[i].query_type))
				{
					memcpy(&(dns_outstanding_hostname_queries[i].ip), p, sizeof(ip_address_t));
				}
#endif
				else
				{
					// Does not look like either an IPv4 or IPv6 address, just set the result to all zeroes.
					memset(&(dns_outstanding_hostname_queries[i].ip), 0, sizeof(ip_address_t));
				}

				dns_outstanding_hostname_queries[i].lifetime = ttl;
				dns_outstanding_hostname_queries[i].life_start = OS_SYS_GET_TIME_TICKS();
				OS_SYS_POSTSEMAPHORE(dns_query_event[i]);
				break;
			}
		}
	dns_unlock_host_list();
}

// The main callback function to process an incoming DNS response, called by the low-level (raw) UDP mechanism.
//
int ProcessIncomingDNSResponse(network_packet_info_t *np, const dns_header_t *dh, int length, uint8_t *output, int output_length)
{
	uint16_t id, flags, qdcount, ancount;
	const uint8_t *p;
	const uint8_t *end;
	uint16_t qtype, qclass, dlen;
	uint32_t ttl;
	int i;

#if defined(DNS_VERBOSE)
	HEXDUMP(dh, length);
#endif

	id = ntohs(dh->id);
	flags = ntohs(dh->flags);

#if defined(DNS_VERBOSE)
	PRINTF("%s: ID = 0x%04x flags = 0x%04x\r\n", __FUNCTION__, id, flags);
#endif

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

#if defined(DNS_VERBOSE)
	PRINTF("qdcount = %u ancount = %u\r\n", qdcount, ancount);
#endif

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

#if defined(DNS_VERBOSE)
		PRINTF("%s: type = 0x%04x class = 0x%04x\r\n", __FUNCTION__, qtype, qclass);
#endif

		p += 4;

		if (p > (end - 5))
		{
			// We ran to the end of the packet.
			return -1;
		}

		ttl    = (0x1000000 * p[0]) + (0x10000 * p[1]) + (0x100 * p[2]) + p[3];
		dlen   = (256 * p[4]) + p[5];
		p += 6;

#if defined(DNS_VERBOSE)
		PRINTF("ttl = %u dlen = %u\r\n", ttl, dlen);
		PRINTF("p = %p end = %p\r\n", p, end);
#endif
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
#if defined(DNS_VERBOSE)
				PUTS("A Record\r\n");
				HEXDUMP(p, dlen);
#endif
				dns_save_information_from_response(id, p, dlen, ttl);
				break;

			case DNS_RR_TYPE_AAAA:
#if defined(DNS_VERBOSE)
				PUTS("AAAA Record\r\n");
				HEXDUMP(p, dlen);
#endif
				dns_save_information_from_response(id, p, dlen, ttl);
				break;

			case DNS_RR_TYPE_CNAME:
#if defined(DNS_VERBOSE)
				PUTS("CNAME\r\n");
#endif
				break;

			default:
				break;
		}

		p += dlen;
	}

	return 0;
}
// ----------------------------------------------------------------------------------------------------------------------
int dns_hostname_resolution_test(const char *hn)
{
	int res;
	ip_address_t ip;
	res = dns_retrieve_host_address(&ip, hn, strlen(hn), 1000);
	if (0 == res)
	{
		print_any_ip_address(&ip, hn);
	}
	else
	{
		PRINTF("%s(%s) res = %d\r\n", __FUNCTION__, hn, res);
	}
	return res;
}

int dns_test(void)
{
	dns_hostname_resolution_test("google.com");
	dns_hostname_resolution_test("jaeos.com");
	return 0;
}

int dns_init(void)
{
	OS_SYS_CREATESEMAPHORE(dns_server_database_lock, 1);
	memset(dns_servers, 0, sizeof(dns_servers));
	return dns_host_data_init();
}
#endif

/*
* ipv6_routing.c
*
*  Created on: Aug 1, 2023
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2023-2024.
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
#include <stdlib.h>
#include <ipv6_routing.h>
#if defined(NETWORK_IPV6_SUPPORTED)
#include <network.h>
#include <ipv6.h>
#include <icmpv6.h>
#include <printing.h>
#include <arp_tables.h>

const ip_address_t *ipv6_choose_our_address(network_interface_t *net, const ip_address_t *peer_ip)
{
#if !defined(IPV6_LINK_LOCAL_ONLY)
	// Peer is some sort of multicast address, use our link local address.
	if (0xff == peer_ip->bytes[0])
	{
		return &(net->net_my_link_local_ip6_address);
	}

	// Peer address is link local, use our link local address.
	if ((0xfe == peer_ip->bytes[0]) && (0x80 == (0xc0 & peer_ip->bytes[1]))) // Link local peer address.
	{
		return &(net->net_my_link_local_ip6_address);
	}

	// If none of the above and we have a valid global address from SLAAC, use that.
	if (net->net_ipv6_gateway.is_valid && net->net_ipv6_gateway.ipv6_slaac_address_ready)
	{
		return &(net->net_ipv6_gateway.my_ipv6_slaac_address);
	}
#endif
	// As a last resort use the Link Local address as default.
	return &(net->net_my_link_local_ip6_address);
}
#if defined (NETWORK_ETHERNET_SUPPORTED)
OS_SYS_Semaphore AddressCacheLock;

static void lockCache(void)
{
	OS_SYS_GETSEMAPHORE(AddressCacheLock, RTOS_TIMEOUT_FOREVER);
}

static void unlockCache(void)
{
	OS_SYS_POSTSEMAPHORE(AddressCacheLock);
}

uint32_t address_cache_last_used_cnt;

#define IPV6_ADDRESS_CACHE_ENTRIES 16

struct ipv6_address_cache_entry
{
	ip_address_t 			ip_addr;
	ethernet_mac_address_t	mac_addr;
	uint16_t				is_valid;
//	uint16_t				is_reachable:1;
	uint16_t				is_router:1;
	uint32_t				last_used;
};
typedef struct ipv6_address_cache_entry ipv6_address_cache_entry_t;
typedef ipv6_address_cache_entry_t *ipv6_address_cache_entry_p;

// Conceptually it is still the 'neighbor cache', but the idea is to eventually include next hop MAC addresses
// which may be routers, etc. not the neighbor's own HW address, thus it will become the 'destination cache'.
// I am using a neutral term 'address cache' to avoid confusion as usage changes.
static ipv6_address_cache_entry_t ipv6_address_cache[IPV6_ADDRESS_CACHE_ENTRIES];
static ipv6_address_cache_entry_t *ipv6_address_cache_index[IPV6_ADDRESS_CACHE_ENTRIES];

void print_ipv6_address_cache_entry(const ipv6_address_cache_entry_t *e)
{
	if (0 == e)
	{
		return;
	}
	PRINTF("Last used: %12u %s, %s\r\n", e->last_used, e->is_valid ? "Valid    ":"Not Valid", e->is_router ? "Router":"");
	print_ip6_address(&(e->ip_addr), "IP Address)");
	print_mac_address(e->mac_addr.bytes, "MAC Address");
}

void print_ipv6_address_cache(int skip_invalid)
{
	ipv6_address_cache_entry_t *e;
	int i;

	PUTS("\r\n-------------------------- IPv6 Hardware Address Cache -------------------\r\n");
	lockCache();
	for (i = 0; i < (IPV6_ADDRESS_CACHE_ENTRIES); i++)
	{
		e = ipv6_address_cache_index[i];
		if (!skip_invalid || e->is_valid)
		{
			PRINTF("%3d ", i);
			print_ipv6_address_cache_entry(e);
		}
	}
	unlockCache();
	PUTS("-----------------------------------------------------------------------\r\n");
}
#if 0
static int ipcmp(const void *ip1, const void *ip2)
{
	return memcmp(ip1, ip2, 16);
}
#endif

// We are comparing the items the indices in the array are pointing to.
static int ipv6_address_cache_entry_indexed_content_cmp(const void *p1, const void *p2)
{
	const ipv6_address_cache_entry_t *pe1 = *((const ipv6_address_cache_entry_t **)p1);
	const ipv6_address_cache_entry_t *pe2 = *((const ipv6_address_cache_entry_t **)p2);
	// PRINTF("Comparing %p, %p (%p, %p)\r\n",p1, p2, pe1, pe2);
	return memcmp(&(pe1->ip_addr), &(pe2->ip_addr), 16);
}

/// Find the entry in the address cache that we are least likely to miss.
int find_best_cache_entry_to_evict(void)
{
	int i;
	int last_used_ix = 0;
	uint32_t last_used = UINT32_MAX;

	for (i = 0; i < IPV6_ADDRESS_CACHE_ENTRIES; i++)
	{
		if (!ipv6_address_cache[i].is_valid)
		{
			return i;
		}

		if (last_used > ipv6_address_cache[i].last_used)
		{
			last_used_ix = i;
			last_used = ipv6_address_cache[i].last_used;
		}
	}

	return last_used_ix;
}

static ipv6_address_cache_entry_t *find_maching_cache_entry(const ipv6_address_cache_entry_t *e)
{
	//PUTS("Searching......");
	void *p = bsearch(&e, ipv6_address_cache_index, IPV6_ADDRESS_CACHE_ENTRIES, sizeof(ipv6_address_cache_entry_p *), ipv6_address_cache_entry_indexed_content_cmp);

	return (0 == p) ? 0 : *(ipv6_address_cache_entry_p *)p;
}

static void sort_cache(void)
{
	//PUTS("Sorting...\r\n");
	qsort(ipv6_address_cache_index, IPV6_ADDRESS_CACHE_ENTRIES, sizeof(ipv6_address_cache_entry_p *), ipv6_address_cache_entry_indexed_content_cmp);
}

static int update_or_add_cache_entry(const ipv6_address_cache_entry_t *e, int update_only)
{
	ipv6_address_cache_entry_t *existing = find_maching_cache_entry(e);
	int ix;

	//PRINTF("existing = %p\r\n", existing);

	if (0 != existing)
	{
		*existing = *e;
		existing->last_used = ++address_cache_last_used_cnt;
		sort_cache();
		return 0;
	}
	else
	{
		// If the update only flag is passed it means do not evict anything, just update
		// an existing entry. So we bail out here.
		if (update_only)
		{
			return 0;
		}

		ix = find_best_cache_entry_to_evict();
		if (0 <= ix)
		{
			ipv6_address_cache[ix] = *e;
			ipv6_address_cache[ix].last_used = ++address_cache_last_used_cnt;
			sort_cache();
			return 0;
		}
	}

	return -1;
}

static void invalidate_cache_entry(ipv6_address_cache_entry_t *e)
{
	memset(e, 0xff, sizeof(ipv6_address_cache_entry_t));
	e->is_valid = 0;
	e->is_router = 0;
}

void invalidate_ipv6_address_cache(void)
{
	int i;

	for (i = 0; i < (IPV6_ADDRESS_CACHE_ENTRIES); i++)
	{
		invalidate_cache_entry(&(ipv6_address_cache[i]));
	}

	address_cache_last_used_cnt = 1;
}

void ipv6_add_or_update_neighbor_information(ip6_address_t *ip_address, const ethernet_mac_address_t *mac, int router, int update_only)
{
	ipv6_address_cache_entry_t entry;

	entry.ip_addr = *ip_address;
	entry.mac_addr = *mac;
	entry.last_used = 0;
	entry.is_router = router;
	entry.is_valid = 1;

#if defined(NETWORK_VERBOSE_ROUTING)
	if (0 != (network_verbose & NETWORK_VERBOSE_ROUTING))
	{
		print_ipv6_address_cache_entry(&entry);
	}
#endif

	lockCache();
		update_or_add_cache_entry(&entry, update_only);
	unlockCache();

#if defined(NETWORK_VERBOSE_ROUTING)
	if (0 != (network_verbose & NETWORK_VERBOSE_ROUTING))
	{
		print_ipv6_address_cache(1);
	}
#endif
}

int get_destination_ethernet_address_ipv6(const ip_address_t *ip_address, ethernet_mac_address_t *mac)
{
	ipv6_address_cache_entry_t *e;
	ipv6_address_cache_entry_t entry;
	entry.ip_addr = *ip_address;
	e = find_maching_cache_entry(&entry);

#if defined(NETWORK_VERBOSE_ROUTING)
	if (0 != (network_verbose & NETWORK_VERBOSE_ROUTING))
	{
		print_ip6_address(ip_address, "Searching for");
	}
#endif

	if (0 == e)
	{
#if defined(NETWORK_VERBOSE_ROUTING)
		if (0 != (network_verbose & NETWORK_VERBOSE_ROUTING))
		{
			PUTS("Could not find entry in Address Cache.\r\n");
		}
#endif
		return -1;
	}

#if defined(NETWORK_VERBOSE_ROUTING)
	if (0 != (network_verbose & NETWORK_VERBOSE_ROUTING))
	{
		print_ipv6_address_cache_entry(e);
	}
#endif

	*mac = e->mac_addr;
	e->last_used = ++address_cache_last_used_cnt;

	return 0;
}

int ipv6_retrieve_mac_address(network_interface_t *net, const ip_address_t *our_ip, const ip_address_t *destination_ip, ethernet_mac_address_t *mac, uint32_t timeout_ms)
{
	int res;
	uint32_t dly_ms = 200;
	do
	{
		res = get_destination_ethernet_address_ipv6(destination_ip, mac);

		if (0 == res)
		{
			return 0;
		}

		res = send_ipv6_request_for_hw_address(net, our_ip, destination_ip);
		OS_SYS_MS_SLEEP(dly_ms);	// Give NDP a chance to retrieve something.
		timeout_ms = (timeout_ms > dly_ms) ? (timeout_ms - dly_ms) : 0;
		dly_ms = (3 * dly_ms) / 2;
	} while (0 != timeout_ms);

	return -1;
}

// Return value: 1 if prefix matches the IP address and 0 if it doesn't.
int ipv6_match_prefix(const ip_address_t *ip, ip_address_t *prefix, int prefix_length)
{
	int i = 0;
	uint8_t mask = 0xff;

	while (0 != prefix_length)
	{
		if (8 > prefix_length)
		{
			mask = mask << (8 - prefix_length);
			return ((ip->bytes[i] & mask) == (prefix->bytes[i] & mask));
		}
		else
		{
			if (ip->bytes[i] != prefix->bytes[i])
			{
				return 0;
			}
		}

		prefix_length -= 8;
		i += 1;
	}

	return 1;
}

int fill_in_destination_hardware_address_ipv6(network_packet_info_t *np, uint32_t timeout_ms)
{
	int res;
//	uint32_t dly_ms = 200;
	ip_address_t *destination_ip;

	if (!np->is_ipv6)
	{
		return -1;
	}

	if (0xFF == np->peer_ip.bytes[0]) // IPv6 multicast address, use special MAC address.
	{
		np->peer_mac.bytes[0] = 0x33;
		np->peer_mac.bytes[1] = 0x33;
		np->peer_mac.bytes[2] = np->peer_ip.bytes[12];
		np->peer_mac.bytes[3] = np->peer_ip.bytes[13];
		np->peer_mac.bytes[4] = np->peer_ip.bytes[14];
		np->peer_mac.bytes[5] = np->peer_ip.bytes[15];
		return 0;
	}

	destination_ip = &(np->peer_ip);

	//print_ip6_address(&(np->our_ip), "My ");
#if !defined(IPV6_LINK_LOCAL_ONLY)
	if (np->net->net_ipv6_gateway.is_valid)
	{
		if (np->net->net_ipv6_gateway.ipv6_slaac_address_ready)
		{
			if (ip6address_equal(&(np->our_ip), &(np->net->net_ipv6_gateway.my_ipv6_slaac_address)))
			{
				if ( !( np->net->net_ipv6_gateway.prefix_on_link &&
						ipv6_match_prefix(destination_ip, &(np->net->net_ipv6_gateway.prefix), np->net->net_ipv6_gateway.prefix_length )))

				{
					destination_ip = &(np->net->net_ipv6_gateway.router_ip_address);
				}
			}
		}
	}
#endif

	//destination_ip = &(np->net->net_ipv6_gateway.router_ip_address); // For testing ONLY.
	//np->our_ip = np->net->net_ipv6_gateway.my_ipv6_slaac_address; // For Test ONLY.

	res = ipv6_retrieve_mac_address(np->net, &(np->our_ip), destination_ip, &(np->peer_mac), timeout_ms);

	return res;
}

// Send probe to find hardware (MAC) address only if it is not cached
// or if the cached value is not the same as the one passed to this function (which would be the sender address
// of e.g. a router advertisement).
// This is to reduce traffic and decrease the number of messages going back and forth when we e.g. receive unsolicited
// router advertisements, where we would normally try to make sure the router's MAC address is refreshed in the address cache.
int conditionally_send_ipv6_request_hw_address(network_interface_t *net, const ip_address_t *ip, ethernet_mac_address_t *src_mac)
{
	int i, res;
	ethernet_mac_address_t cached_mac;

	res = get_destination_ethernet_address_ipv6(ip, &cached_mac);

	if ((0 == res) && (0 != src_mac))
	{
		for (i = 0; i < ETHERNET_MAC_ADDRESS_LENGTH; i++)
		{
			if (cached_mac.bytes[i] != src_mac->bytes[i])
			{
				res = -1;
				break;
			}
		}
	}

	if (0 != res)
	{
		res = send_ipv6_request_for_hw_address(net, &(net->net_my_link_local_ip6_address), ip);
	}

	return res;
}

#undef RUN_CACHE_TEST

#if defined(RUN_CACHE_TEST)
static void ipv6_cache_quick_test(void)
{
	ipv6_address_cache_entry_t entry;
	PUTS("IPv6 Neghbor Cache Test....\r\n");
	memset(&entry, 0, sizeof(entry));
	entry.ip_addr.bytes[0] = 0xfe; entry.ip_addr.bytes[15] = 0x02;
	entry.mac_addr.bytes[0]=0xff; entry.mac_addr.bytes[4]=0x01; entry.mac_addr.bytes[5] = 0x02;
	entry.last_used = 0;
	entry.is_valid = 1;
	update_or_add_cache_entry(&entry, 0);
	print_ipv6_address_cache(0);

	entry.ip_addr.bytes[0] = 0xfe; entry.ip_addr.bytes[15] = 0x01;
	entry.mac_addr.bytes[0]=0xff; entry.mac_addr.bytes[4]=0x01; entry.mac_addr.bytes[5] = 0x01;
	update_or_add_cache_entry(&entry, 0);
	print_ipv6_address_cache(0);

	update_or_add_cache_entry(&entry, 0);
	print_ipv6_address_cache(0);
}
#endif

int ipv6_routing_init(void)
{
	int i;

	OS_SYS_CREATESEMAPHORE(AddressCacheLock, 1);

	for (i = 0; i < (IPV6_ADDRESS_CACHE_ENTRIES); i++)
	{
		invalidate_cache_entry(&(ipv6_address_cache[i]));
		ipv6_address_cache_index[i] = &ipv6_address_cache[i];
	}

#if defined(RUN_CACHE_TEST)
	print_ipv6_address_cache(1);
	ipv6_cache_quick_test();
#endif
	invalidate_ipv6_address_cache();
	return 0;
}
#else
int ipv6_routing_init(void)
{
	return 0;
}
#endif // NETWORK_ETHERNET_SUPPORTED
#endif // NETWORK_IPV6_SUPPORTED

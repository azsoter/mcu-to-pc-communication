/*
* arp_tables.c
*
*  Created on: Nov 23, 2020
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

#include <string.h>
#include <os_sys.h>
#include <network_config.h>
#if defined(NETWORK_ETHERNET_SUPPORTED)
#include <network.h>
#include <arp_tables.h>
#include <printing.h>
#if defined(NETWORK_IPV6_SUPPORTED)
#include <ipv6.h>
#include <ipv6_routing.h>
#endif

struct arp_table_entry
{
	ip4_address_t 			ip_addr;
	ethernet_mac_address_t	mac_addr;
	uint32_t				last_used;
};
typedef struct arp_table_entry arp_table_entry_t;

uint32_t arp_tables_last_used_cnt;

// Lock is only used to prevent simultaneous access to the same entry, such as a read and a write occurring at the same time.
// We assume that there is only one thread writing, and entries are not changed by anything else.
OS_SYS_Semaphore ArpTableLock;

void lockArpTables(void)
{
	OS_SYS_GETSEMAPHORE(ArpTableLock, RTOS_TIMEOUT_FOREVER);
}

void unlockArpTables(void)
{
	OS_SYS_POSTSEMAPHORE(ArpTableLock);
}

#define NUMBER_OF_ARP_TABLE_ENTRIES 16

arp_table_entry_t arp_table[NUMBER_OF_ARP_TABLE_ENTRIES] =
{
//		{ IP4_ADDRESS(192, 168, 2, 28), { {0xC8, 0x5B, 0x76, 0x7C, 0x12, 0x7F}}, 0 },
};

int get_destination_ethernet_address(ip4_address_t ip_address, ethernet_mac_address_t *mac)
{
	int i;
	int found = 0;

	// print_ip_address(ip_address, "Searching for");

	for (i = 0; i < NUMBER_OF_ARP_TABLE_ENTRIES; i++)
	{
		lockArpTables();
		// print_ip_address(arp_table[i].ip_addr, "Table entry");
		if (ip_address == arp_table[i].ip_addr)
		{
			*mac = arp_table[i].mac_addr;
			arp_table[i].last_used = ++arp_tables_last_used_cnt;
			found = 1;
		}
		unlockArpTables();

		if (found)
		{
			break;
		}
	}

	return found ? 0 : -1;
}

void add_arp_table_entry_ipv4(ip4_address_t ip_address, const ethernet_mac_address_t *mac)
{
	int i;
	int done = 0;
	int oldest_ix = -1;
	uint32_t oldest_timestamp = 0xFFFFFFFF;

		for (i = 0; i < NUMBER_OF_ARP_TABLE_ENTRIES; i++)
		{
			lockArpTables();
			if (ip_address == arp_table[i].ip_addr)
			{
				// We already have this IP address in the table, update the MAC address.
				arp_table[i].mac_addr = *mac;
				arp_table[i].last_used = ++arp_tables_last_used_cnt;
				done = 1;
			}
			unlockArpTables();
			if (done)
			{
				return;
			}
		}

		// Try to find an empty slot.
		for (i = 0; i < NUMBER_OF_ARP_TABLE_ENTRIES; i++)
		{
			lockArpTables();
			if (0 == arp_table[i].ip_addr)
			{
				arp_table[i].ip_addr = ip_address;
				arp_table[i].mac_addr = *mac;
				arp_table[i].last_used = ++arp_tables_last_used_cnt;
				done = 1;
			}
			else
			{
				// In case there is no empty slot, we want to find the least recently used entry.
				if (oldest_timestamp > arp_table[i].last_used)
				{
					oldest_ix = i;
					oldest_timestamp = arp_table[i].last_used;
				}
			}
			unlockArpTables();
			if (done)
			{
				return;
			}
		}

		// This part would not work if there were more than ones threads writing to the table.
		// I.e. If there were more than one threads writing someone could have overwritten the oldest entry
		// since we have found it.
		// We would need some more elaborate locking -- or just keep the lock locked for the duration of the entire function.

		if (oldest_ix >= 0) // This should always be true.
		{
			lockArpTables();
			arp_table[oldest_ix].ip_addr = ip_address;
			arp_table[oldest_ix].mac_addr = *mac;
			arp_table[oldest_ix].last_used = ++arp_tables_last_used_cnt;
			unlockArpTables();
		}
		else
		{
			PUTS("ERROR: Could not insert ARP table entry.\r\n");
		}
}
/*
void add_arp_table_entry_ipv4(ip4_address_t ip4address, const ethernet_mac_address_t *mac)
{
	ip_address_t ip_addr;
	SET_IPv4_Addr(ip_addr, ip4address);
	add_arp_table_entry(ip_addr, mac);
}
*/

#if defined(NETWORK_IPV4_SUPPORTED)
OS_SYS_Semaphore ArpBufferLock;

DATA_ALIGN4(uint8_t arp_transmit_buffer[NETWORK_SPACE_NEEDED_FOR_HW_HEADERS + sizeof(etharp_header_t)]);

int arp_request_hardware_address(const network_interface_t *net, uint32_t target_ip, uint32_t source_ip)
{
	int res;
	OS_SYS_GETSEMAPHORE(ArpBufferLock, RTOS_TIMEOUT_FOREVER);
	res = send_arp_request(net, arp_transmit_buffer, target_ip, source_ip);
	OS_SYS_POSTSEMAPHORE(ArpBufferLock);
	return res;
}


// ---------------------------------------------------------------------------------------
// Our routing routine.
// If finds the hardware address in the ARP table and fills it in in the info structure.
// If the target is not on the same network, it will use the gateway's hardware address instead.
int fill_in_destination_hardware_address_ipv4(network_packet_info_t *np, uint32_t timeout_ms)
{
	int res;
	uint32_t dly_ms = 200;
	ip4_address_t destination_ip;
	// ip_address_t dst_ip;
	const network_interface_t *net = np->net;

#if defined(NETWORK_IPV6_SUPPORTED)
	if (np->is_ipv6)
	{
		return -1;
	}
#endif

	destination_ip = IPv4_Addr(np->peer_ip);

	if (0xFFFFFFFFUL == destination_ip) // Broadcast.
	{
		memset(&(np->peer_mac.bytes), 0xFF, ETHERNET_MAC_ADDRESS_LENGTH);
		return 0;
	}

	if (0xE0000000 == (0xF0000000 & destination_ip)) // IPv4 multicast addresses start with 1110b.
	{
		np->peer_mac.bytes[0] = 0x01; // Build the corresponding multicast MAC address.
		np->peer_mac.bytes[1] = 0x00;
		np->peer_mac.bytes[2] = 0x5e;
		np->peer_mac.bytes[3] = (uint8_t)((destination_ip) >> 16);
		np->peer_mac.bytes[4] = (uint8_t)((destination_ip) >> 8);
		np->peer_mac.bytes[5] = (uint8_t)(destination_ip);
		return 0;
	}

	if ((IPv4_Addr(np->our_ip) & net->net_netmask) != (destination_ip & net->net_netmask))
	{
		// The destination IP is not on the local network, send stuff to the gateway instead.
		destination_ip = net->net_gateway;
	}

	if ((0 == destination_ip) || (DUMMY_IP4_ADDRESS == destination_ip))
	{
		return -1;
	}

	do {
		// SET_IPv4_Addr(dst_ip, destination_ip);
		res = get_destination_ethernet_address(destination_ip, &(np->peer_mac));

		if (0 == res)
		{
			return 0;
		}

		res = arp_request_hardware_address(np->net, destination_ip, IPv4_Addr(np->our_ip));
		OS_SYS_MS_SLEEP(dly_ms);	// Give ARP a chance to retrieve something.
		timeout_ms = (timeout_ms > dly_ms) ? (timeout_ms - dly_ms) : 0;
		dly_ms = (3 * dly_ms) / 2;
	} while (0 != timeout_ms);

	return -1;
}
#endif

int fill_in_destination_hardware_address(network_packet_info_t *np, uint32_t timeout_ms)
{
	if (is_loopback_address(&(np->peer_ip)))
	{
		np->peer_mac = np->our_mac;
		return 0;
	}

#if defined(NETWORK_IPV6_SUPPORTED)
	if (np->is_ipv6)
	{
		return fill_in_destination_hardware_address_ipv6(np, timeout_ms);
	}
#endif
#if defined(NETWORK_IPV4_SUPPORTED)
	return fill_in_destination_hardware_address_ipv4(np, timeout_ms);
#else
	return -1;
#endif
}

int arp_tables_init(void)
{
	OS_SYS_CREATESEMAPHORE(ArpTableLock, 1);
#if defined(NETWORK_IPV4_SUPPORTED)
	OS_SYS_CREATESEMAPHORE(ArpBufferLock, 1);
#endif
	arp_tables_last_used_cnt = 0;
	return 0;
}
#endif // NETWORK_ETHERNET_SUPPORTED

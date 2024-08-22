/*
* arp.c
*
*  Created on: Nov 11, 2023
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2023.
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

#include <stdint.h>
#include <network_config.h>

#if defined(NETWORK_IPV4_SUPPORTED) && defined(NETWORK_ETHERNET_SUPPORTED)
#include <os_sys.h>
#include <network.h>
#include <ethernet.h>
#include <arp_tables.h>
#include <printing.h>

// These are still global........
// They only seem to be used by DHCP, perhaps rework and remove them later? **TODO**
ip4_address_t arp_reply_ip_address = 0; // Set by the requester.
ethernet_mac_address_t arp_reply_mac_address; // Set by processing the ARP packet.
OS_SYS_Time last_arp_request_time = 0;

int create_arp_response(const network_interface_t *net, etharp_header_t *header, const uint8_t *target_mac, ip4_address_t target_ip)
{
	int i;
	header->htype = htons(1); // Ethernet.
	header->ptype = htons(ETHERTYPE_IP);
	header->hlen  = 6;
	header->plen  = 4;
	header->oper = htons(ETH_ARP_OPER_REPLY);
	for (i = 0; i < 6; i++)
	{
		header->sha[i] = net->net_my_hw_addr.bytes[i];
		header->tha[i] = target_mac[i];
	}
	header->spa = htonl(net->net_my_ip_addr);
	header->tpa = htonl(target_ip);
	return 0;
}
// ---------------------------------------------------------------------------------------------------
int create_arp_request(const network_interface_t *net, etharp_header_t *header, uint32_t target_ip, uint32_t source_ip)
{
	int i;
	header->htype = htons(1); // Ethernet.
	header->ptype = htons(ETHERTYPE_IP);
	header->hlen  = 6;
	header->plen  = 4;
	header->oper = htons(ETH_ARP_OPER_REQUEST);
	for (i = 0; i < 6; i++)
	{
		header->sha[i] = net->net_my_hw_addr.bytes[i];
		//header->tha[i] = 0xFF;
		header->tha[i] = 0;
	}
	header->spa = htonl(source_ip);
	header->tpa = htonl(target_ip);
	return 0;
}

int send_arp_request(const network_interface_t *net, uint8_t *buffer, uint32_t target_ip, uint32_t source_ip)
{
	int res;
	int i;
	etharp_header_t *arph;

	OS_SYS_ASSERT(0 != net); // Sanity check.

	arph = (etharp_header_t *)(buffer + net->net_hw_header_size);

	arp_reply_ip_address = target_ip;
	for (i = 0; i < 6; i++)
	{
		arp_reply_mac_address.bytes[i] = 0;
	}

	res = create_arp_request(net, arph, target_ip, source_ip);
	if (0 != res)
	{
		return res;
	}

	create_ethernet_header(net, buffer, ETHERTYPE_ARP, 0, 1);

#if defined(NETWORK_VERBOSE_ARP)
	if (0 != (network_verbose & NETWORK_VERBOSE_ARP))
	{
		PUTS("Sending ARP Request:\r\n");
		print_ethernet_header(buffer);
		print_arp_packet(arph);
		HEXDUMP(buffer, sizeof(struct etharp_header) + net->net_hw_header_size);
	}
#endif

	last_arp_request_time = OS_SYS_GET_TIME_TICKS();
	return ethernet_transmit_data_packet_with_retries(net, buffer, sizeof(struct etharp_header) + net->net_hw_header_size, ETHERNET_BUFFER_FULL_RETRIES);
}
// ---------------------------------------------------------------------------------------------------
int process_arp(network_packet_info_t *np, struct etharp_header *header, int length, uint8_t *output, int output_length)
{
	ip4_address_t sourceIP = ntohl(header->spa);
	ip4_address_t destinationIP = ntohl(header->tpa);
	ip4_address_t my_ip = np->net->net_my_ip_addr;
	uint16_t operation = ntohs(header->oper);
	uint16_t ptype = ntohs(header->ptype);

	if (length < sizeof(struct etharp_header))
	{
#if defined(NETWORK_VERBOSE_ARP)
		if (0 != (network_verbose & NETWORK_VERBOSE_ARP))
		{
			PRINTF("ARP: Packet too short (length = %d).\r\n", length);
		}
#endif
		return -1;
	}

	if (ETHERTYPE_IP != ptype)
	{
#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_ARP))
	{
		PUTS("ARP: Not related to IP4, bailing out.\r\n");
	}
#endif
		return -1;
	}

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_ARP))
	{
		print_arp_packet(header);
	}
#endif

	switch(operation)
	{
	case ETH_ARP_OPER_REQUEST:
#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_ARP))
		{
			PUTS("ARP Request\r\n");
		}
#endif
		if ((DUMMY_IP4_ADDRESS == my_ip) || (0 == my_ip))
		{
#if defined(NETWORK_VERBOSE)
			if (0 != (network_verbose & NETWORK_VERBOSE_ARP))
			{
				PUTS("ARP: We don't have an IP address yet, ignoring ARP request.\r\n");
			}
#endif
			return -1;
		}

		//print_ip_address(destinationIP, "Searching for");
		if ((destinationIP == my_ip) && (sourceIP != my_ip))
		{
			if (sizeof(struct etharp_header) <= output_length)
			{
				//print_ip_address(sourceIP, "Source IP");
				if (0 == create_arp_response(np->net, (etharp_header_t *)output, header->sha, sourceIP))
				{
#if defined(NETWORK_VERBOSE)
					if (0 != (network_verbose & NETWORK_VERBOSE_ARP))
					{
						PUTS("ARP: Sending response:\r\n");
						print_arp_packet((struct etharp_header *)output);
					}
#endif
					return sizeof(struct etharp_header);
				}
			}
			return -1;
		}
		break;

	case ETH_ARP_OPER_REPLY:
#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_ARP))
		{
			PUTS("ARP Reply\r\n");

		}
#endif
		if (0 != sourceIP)
		{
			add_arp_table_entry_ipv4(sourceIP, (ethernet_mac_address_t *)(header->sha));
		}

		if (sourceIP == arp_reply_ip_address)
		{
			arp_reply_mac_address = *(ethernet_mac_address_t *)(header->sha);
		}

		break;
	default:
#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_ARP))
		{
			PUTS("Unrecognized ARP command.\r\n");
		}
#endif
		break;
	}
	return -1;
}
#endif // NETWORK_IPV4_SUPPORTED && NETWORK_ETHERNET_SUPPORTED



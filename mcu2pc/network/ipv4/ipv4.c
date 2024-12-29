/*
* ipv4.c
*
*  Created on: Feb 10, 2021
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
#if defined(NETWORK_IPV4_SUPPORTED)
#include <network.h>
#include <ipv4.h>
#include <dhcp.h>
#if defined(NETWORK_TCP_SUPPORTED)
#include <tcp.h>
#endif
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
#include <udp_api.h>
#endif
#include <formatted_printing.h>
#include <printing.h>

#if defined(CONFIG_INCLUDE_OUTGOING_PING)
#include <ping.h>
#endif

#if defined(NETWORK_VERBOSE)
// ------------------------------------ Printing ----------------------------------------------------
void print_arp_packet(struct etharp_header *header)
{
	PRINTF("Protocol type: %#06x operation = %#06x\r\n", ntohs(header->ptype), ntohs(header->oper));
	print_ip4_address(ntohl(header->spa), "Source");
	print_mac_address(header->sha, "Source");
	print_ip4_address(ntohl(header->tpa), "Destination");
	print_mac_address(header->tha, "Destination");
}

char *format_ip4_address(ip4_address_t ipaddr, char *buffer)
{
	SNPRINTF(buffer, 16, "%u.%u.%u.%u", (0x00FF & (ipaddr >> 24)), (0x00FF & (ipaddr >> 16)), (0x00FF & (ipaddr >> 8)), (0x00FF & ipaddr));
	return buffer;
}

void print_ip4_address(ip4_address_t ipaddr, const char *name)
{
	PRINTF("%s IP Address = %d.%d.%d.%d\r\n", name, (0x00FF & (ipaddr >> 24)), (0x00FF & (ipaddr >> 16)), (0x00FF & (ipaddr >> 8)), (0x00FF & ipaddr));
}

void print_ip4_header(struct ip4_header *header)
{
    PRINTF("IP4 Header: Version=%d IHL=%d\r\n",
    	  (header->version_and_ihl & IP4_HEADER_VERSION_MASK) >> IP4_HEADER_VERSION_SHIFT,
		  (header->version_and_ihl & IP4_HEADER_IHL_MASK) >> IP4_HEADER_IHL_SHIFT);
    PRINTF("DSCP=0x%02x ECN=0x%02x\r\n", 0x3F & (header->dscp_ecn >> 2), 3 & header->dscp_ecn);
    PRINTF("Flags = 0x%04x Segment Offset = 0x%04X\r\n", ntohs(header->flags) & IP4_HEADER_FLAGS_MASK,\
    		ntohs(header->flags) & IP4_HEADER_SEGMENT_OFFSET_MASK);
    PRINTF("Total Length = %d Identification = 0x%04x\r\n", ntohs(header->total_length), ntohs(header->identification));
    PRINTF("TTL = %d Protocol = %d Header Checksum =0x%04x\r\n", header->ttl, header->protocol, ntohs(header->header_checksum));
    print_ip4_address(ntohl(header->source_ip), "Source");
    print_ip4_address(ntohl(header->destination_ip), "Destination");
}
#endif
// ---------------------------------------------------------------------------------------------------
int process_icmp(network_packet_info_t *np, icmp_header_t *header, int length, uint8_t *output, int output_length)
{
	struct icmp_header *oh;
	uint8_t code = header->code;
	uint8_t type = header->type;
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
	uint16_t checksum;
#endif

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_ICMP))
	{
		PRINTF("ICMP code = %#04x, type = %#04x\r\n", code, type);
	}
#endif

#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
		if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV4 & np->net->net_offload_checksum))
		{
			checksum = in_checksum((uint8_t *)header, length);
#if defined(NETWORK_VERBOSE_CHECKSUM)
			if (0 != (network_verbose & NETWORK_VERBOSE_CHECKSUM))
			{
				PRINTF("Incoming ICMPv4 checksum = %04x\r\n", checksum);
			}
#endif
			if (0 != checksum)
			{
#if defined(NETWORK_VERBOSE_CHECKSUM)
				if (0 != (network_verbose & NETWORK_VERBOSE_CHECKSUM))
				{
					PUTS("ICMPv4 Checksum incorrect.\r\n");
				}
#endif
				return -1;
			}
		}
#endif

	if ((0 == code) && (ICMP_TYPE_ECHO_REQUEST == type)) // Echo request. Answer it.
	{
#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_ICMP))
	{
		PUTS("ICMP Echo request.\r\n");
	}
#endif

		if (length > output_length)
		{
			return -1;
		}

		memcpy(output, header, length);
		oh = (icmp_header_t *)output;
		oh->code = 0;
		oh->type = ICMP_TYPE_ECHO_REPLY;
		oh->checksum = 0;
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
		if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV4 & np->net->net_offload_checksum))
		{
			set_icmp_checksum(oh, length);
		}
#endif
		// HEXDUMP(oh, length);
		return length;
	}
	else 	if ((0 == code) && (ICMP_TYPE_ECHO_REPLY == type))
	{
#if defined(CONFIG_INCLUDE_OUTGOING_PING)
		handle_incoming_echo_reply(np, header);
#endif
	}
	return 0;
}
// ------------------------------------------------------------------------------------------
int create_ip4_header(const network_packet_info_t *np, struct ip4_header *oh, uint16_t total_length)
{
	static uint16_t ip4_identification;

	oh->version_and_ihl = 0x45;
	oh->dscp_ecn = 0;
	oh->total_length = htons(total_length);
	oh->identification = htons(ip4_identification++);
	oh->flags = htons(IP4_FLAGS_DONT_FRAGMENT);
	oh->ttl = 128;
	oh->protocol = np->protocol;
	oh->header_checksum = 0; // Will be filled by HW or by software later.
	oh->destination_ip = htonl(IPv4_Addr(np->peer_ip));
	oh->source_ip = htonl(IPv4_Addr(np->our_ip));
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
	if (0 == (NET_OFFLOAD_CHECKSUM_IPV4 & np->net->net_offload_checksum))
	{
		oh->header_checksum = in_checksum((uint8_t *)oh, sizeof(ip4_header_t));
	}
#endif
	return sizeof(ip4_header_t);
}
// ------------------------------------------------------------------------------------------
int process_udp_ipv4(network_packet_info_t *np, struct udp_header *header, int length, uint8_t *output, int output_length)
{
	int res = 0;
	int udp_length = ntohs(header->length);
	int header_length;
	np->our_port = ntohs(header->destination_port);
	np->peer_port = ntohs(header->source_port);

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_UDP))
	{
		PRINTF("UDP Source port = %d\r\n", np->peer_port);
		PRINTF("UDP Destination port = %d\r\n", np->our_port);
		PRINTF("UDP Length = %d\r\n", udp_length);
	}
#endif

	if (length > udp_length)
	{
		length = udp_length;
	}

	np->payload_offset = ((uint8_t *)(header + 1)) - np->buffer;

	res = process_udp_datagram(np, (uint8_t *)(header + 1), length - sizeof(udp_header_t), output + sizeof(udp_header_t), output_length - sizeof(udp_header_t));

	if (NETWORK_ERROR_PORT_NOT_OPEN == res)
	{
#if defined(NETWORK_IPV4_DHCP_SUPPORTED)
		if ((DHCP_CLIENT_PORT == ntohs(header->destination_port)) && (DHCP_SERVER_PORT == ntohs(header->source_port)))
		{
			res = process_dhcp_packet(np, (dhcp_header_t *)(header + 1), length - sizeof(struct udp_header),
										output + sizeof(struct udp_header), output_length - sizeof(struct udp_header));
		}
		else
		{
#endif
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
			res = process_udp_socket_data(np, (uint8_t *)(header + 1), length - sizeof(struct udp_header),
									output + sizeof(struct udp_header), output_length - sizeof(struct udp_header));
			if (NETWORK_ERROR_PORT_NOT_OPEN == res)
			{
				return res;
			}
#else

			return NETWORK_ERROR_PORT_NOT_OPEN;
#endif
#if defined(NETWORK_IPV4_DHCP_SUPPORTED)
		}
#endif
	}
	if (res > 0)
	{
#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_UDP))
		{
			PUTS("UDP Response.\r\n");
		}
#endif
		header_length = create_udp_header(np, (struct udp_header *)output, res + sizeof(struct udp_header));
		return res + header_length;
	}

	return (0 == res) ? 0 : -1;
}
// ------------------------------------------------------------------------------------------
#if defined(NETWORK_ETHERNET_SUPPORTED)
// Return non-zero if it is a multicast address that we are interested in.
//
int ipv4_check_multicast_mac(const network_interface_t *net, const ethernet_mac_address_t *mac)
{
	// IPv4 multicast range.
	if ((0x01 != mac->bytes[0]) || (0x00 != mac->bytes[1])  || (0x5e != mac->bytes[2]))
	{
		return 0;
	}
#if defined(NETWORK_MDNS_SUPPORT)
	// Multicast address for mDNS.
	if (((uint8_t)((MDNS_IPV4_ADDRESS) >> 16) == mac->bytes[3])
		&& ((uint8_t)((MDNS_IPV4_ADDRESS) >> 8) == mac->bytes[4])
		&& ((uint8_t)(MDNS_IPV4_ADDRESS) == mac->bytes[5]))
	{
		return 1;
	}
#endif
	return 0;
}
#endif
// ------------------------------------------------------------------------------------------
int process_ipv4(network_packet_info_t *np, struct ip4_header *header, int length, uint8_t *output, int output_length)
{
	int res = -1;
	int total_length;
	int header_length;
	icmp_header_t *icmph;
	ip4_address_t our_ip;
	network_interface_t *net;
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
	uint16_t checksum;
#endif

	net = np->net;

	if (0 == net)
	{
		return -1;
	}

	np->protocol = header->protocol;
	SET_IPv4_Addr(np->peer_ip, ntohl(header->source_ip));
	our_ip = ntohl(header->destination_ip);
	SET_IPv4_Addr(np->our_ip, our_ip);
	total_length = ntohs(header->total_length);
	uint8_t version = (header->version_and_ihl & IP4_HEADER_VERSION_MASK) >> IP4_HEADER_VERSION_SHIFT;
	uint8_t ihl = (header->version_and_ihl & IP4_HEADER_IHL_MASK) >> IP4_HEADER_IHL_SHIFT;
	header_length = ihl * 4;
    uint8_t *payload = ((uint8_t *)header) + header_length;

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_IP4))
	{
		print_ip4_header(header);
	}
#endif

	if ((net->net_my_ip_addr != our_ip) && (0xFFFFFFFF != our_ip)
#if defined(NETWORK_MDNS_SUPPORT)
			&& (MDNS_IPV4_ADDRESS != our_ip)
#endif
	   )
	{
		// Not ours, and not broadcast, ignore it.
		return 0;
	}

	if ((4 != version) || (ihl < 5))
	{
#if defined(NETWORK_VERBOSE_IP4)
		if (0 != (network_verbose & NETWORK_VERBOSE_IP4))
		{
			PRINTF("IPv4: Damaged packet version = %u ihl = %u\r\n", version, ihl);
		}
#endif
		// Something is wrong with the packet, drop it.
		return -1;
	}

	if (0 != (ntohs(header->flags) & (IP4_FLAGS_MORE_FRAGMENTS | IP4_HEADER_SEGMENT_OFFSET_MASK)))
	{
#if defined(NETWORK_VERBOSE_IP4)
		if (0 != (network_verbose & NETWORK_VERBOSE_IP4))
		{
			PUTS("IPv4: Dropping packet fragment!\r\n");
		}
#endif
		// We do not do fragmented packets.
		return -2;
	}

	if (length > total_length)
	{
		// Short MAC packets have extra bytes, trim them off.
		length = total_length;
	}

	np->payload_offset += sizeof(ip4_header_t);

	switch(np->protocol)
	{
		case IP4_PROTOCOL_ICMP:
			res = process_icmp(np, (icmp_header_t *)payload,
								length - header_length,
								output + net->net_ip4_header_size,
								output_length - net->net_ip4_header_size);
			break;

#if defined(NETWORK_TCP_SUPPORTED)
		case IP_PROTOCOL_TCP:
#if defined(NETWORK_VERBOSE)
			if (0 != (network_verbose & NETWORK_VERBOSE_IP4))
			{
				PUTS("TCP\r\n");
			}
#endif
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
			if (0 == (NET_OFFLOAD_CHECKSUM_TCP_IPV4 & net->net_offload_checksum))
			{
				checksum = calculate_tcp_checksum_ipv4(header, (tcp_segment_header_t *)payload);
				if (0 != checksum)
				{
#if defined(NETWORK_VERBOSE_CHECKSUM)
					if (0 != (network_verbose & NETWORK_VERBOSE_CHECKSUM))
					{
						PUTS("IPv4 TCP Checksum incorrect.\r\n");
					}
#endif
					return -1;
				}
			}
#endif	// defined(NETWORK_SOFTWARE_CHECKSUMS)
			res = process_tcp(np, (tcp_segment_header_t *)payload,
						length - header_length,
						output + net->net_ip4_header_size,
						output_length - net->net_ip4_header_size);
			break;
#endif

		case IP_PROTOCOL_UDP:
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
			if (0 == (NET_OFFLOAD_CHECKSUM_UDP_IPV4 & net->net_offload_checksum))
			{
				if (0 != ((udp_header_t *)payload)->checksum) // In IPv4 UDP checksum zero means don't check.
				{
					checksum = calculate_udp_checksum_ipv4(header, (udp_header_t *)payload);
					if (0 != checksum)
					{
#if defined(NETWORK_VERBOSE_CHECKSUM)
						if (0 != (network_verbose & NETWORK_VERBOSE_CHECKSUM))
						{
							PUTS("IPv4 UDP Checksum incorrect.\r\n");
						}
#endif
						return -1;
					}
				}
			}
#endif	// defined(NETWORK_SOFTWARE_CHECKSUMS)
			res = process_udp_ipv4(np, (struct udp_header *)payload,
						length - header_length,
						output + net->net_ip4_header_size,
						output_length - net->net_ip4_header_size);
			if ((NETWORK_ERROR_PORT_NOT_OPEN == res) && (net->net_my_ip_addr == our_ip)) // No open port, and it wasn't a broadcast.
			{
				memcpy(output + net->net_ip4_header_size + sizeof(icmp_header_t), header, 64);
				icmph = (icmp_header_t *)(output + net->net_ip4_header_size);
				icmph->type = ICMP_TYPE_DESTINATION_UNREACHABLE;
				icmph->code = ICMP_CODE_DESTINATION_PORT_UNREACHABLE;
				icmph->some_stuff = 0; // Dummy.
				icmph->checksum = 0; // To be filled by hardware, or by software below.
				np->protocol = IP4_PROTOCOL_ICMP;
				res = sizeof(icmp_header_t) + 64;
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
				if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV4 & net->net_offload_checksum))
				{
					set_icmp_checksum(icmph, res);
				}
#endif
			}
			break;

		default:
			if (net->net_my_ip_addr == our_ip) // Not a broadcast.
			{
				memcpy(output + net->net_ip4_header_size + sizeof(icmp_header_t), header, 64);
				icmph = (icmp_header_t *)(output + np->net->net_ip4_header_size);
				icmph->type = ICMP_TYPE_DESTINATION_UNREACHABLE;
				icmph->code = ICMP_CODE_DESTINATION_PROTOCOL_UNREACHABLE;
				icmph->some_stuff = 0; // Dummy.
				icmph->checksum = 0; // To be filled by hardware.
				np->protocol = IP4_PROTOCOL_ICMP;
				res = sizeof(icmp_header_t) + 64;
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
				if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV4 & net->net_offload_checksum))
				{
					set_icmp_checksum(icmph, res);
				}
#endif
			}
			else
			{
				res = -1;
			}
			break;
	}

	if (res > 0)
	{
		total_length = res + net->net_ip4_header_size;
		SET_IPv4_Addr(np->our_ip, net->net_my_ip_addr); // Use our IP address even if the incoming packet was sent to a broadcast address.
		create_ip4_header(np, (ip4_header_t *)output, total_length);
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
		switch(np->protocol)
		{
			case IP_PROTOCOL_UDP:
				if (0 == (NET_OFFLOAD_CHECKSUM_UDP_IPV4 & net->net_offload_checksum))
				{
					((udp_header_t *)(output + net->net_ip4_header_size))->checksum =
						calculate_udp_checksum_ipv4((ip4_header_t *)output, (udp_header_t *)(output + net->net_ip4_header_size));
				}
				break;
#if defined(NETWORK_TCP_SUPPORTED)
			case IP_PROTOCOL_TCP:
				if (0 == (NET_OFFLOAD_CHECKSUM_TCP_IPV4 & net->net_offload_checksum))
				{
					((tcp_segment_header_t *)(output + net->net_ip4_header_size))->checksum =
						calculate_tcp_checksum_ipv4((ip4_header_t *)output, (tcp_segment_header_t *)(output + net->net_ip4_header_size));
				}
				break;
#endif
			default:
				break;
		}
#endif
		return total_length;
	}
	return res;
}

// ---------------------------------------------------------------------
// Maximum Datagram Data Size for IPv4.
uint16_t network_MDDS4(network_interface_t *net)
{
	return net->net_mtu - net->net_ip4_header_size;
}
// ---------------------------------------------------------------------
int is_ip4_address_ours(const network_interface_t *net, ip4_address_t address)
{
	return (net->net_is_ready) && (address == net->net_my_ip_addr);
}
// ---------------------------------------------------------------------
int ipv4_init_interface(network_interface_t *net)
{
	OS_SYS_ASSERT(0 != net);

	net->net_ip4_header_size = sizeof(ip4_header_t);
	return 0;
}

int ipv4_init(void)
{
#if defined(NETWORK_ETHERNET_SUPPORTED)
	return arp_init();
#else
	return 0;
#endif
}
#endif

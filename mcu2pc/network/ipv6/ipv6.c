/*
* ipv6.c
*
*  Created on: Jan 28, 2021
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
#include <network.h>
#include <ethernet.h>
#include <ipv6.h>
#include <icmpv6.h>
#include <ipv6_routing.h>
#include <managed_buffers.h>
#include <os_sys.h>
#if defined(NETWORK_TCP_SUPPORTED)
#include <tcp.h>
#endif
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
#include <udp_api.h>
#endif
#include <printing.h>
#include <arp_tables.h>
#include <ppp.h>

#if defined(NETWORK_MDNS_SUPPORT)
#include <dns_internal.h>
#endif

#if defined(NETWORK_IPV6_SUPPORTED)

const uint8_t solicited_node_multicast_prefix[13] = { 0xFF, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0xFF };
const ip6_address_t ipv6_all_zeroes      = { 0 };
const ip6_address_t ipv6_all_nodes_ll    = { { 0xff, 0x02, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 1 } };
const ip6_address_t ipv6_all_routers_ll  = { { 0xff, 0x02, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 2 } };
const ip6_address_t ipv6_mld_v2_reports  = { { 0xff, 0x02, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0x16 } };

#if defined(NETWORK_MDNS_SUPPORT)
const ip6_address_t ipv6_mdns_ll  = { { 0xff, 0x02, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0xfb } };
#endif

// https://tools.ietf.org/html/rfc4861

// For locking router/gateway status updates based on router advertisement / NDP and periodic housekeeping.
// While most field are only update in one task, some may need updates from both.
// Just use a master lock (not a fine grained one).
OS_SYS_Semaphore ipv6_router_update_lock;

void lock_ipv6_router_config(void)
{
	OS_SYS_GETSEMAPHORE(ipv6_router_update_lock, RTOS_TIMEOUT_FOREVER);
}

void unlock_ipv6_router_config(void)
{
	OS_SYS_POSTSEMAPHORE(ipv6_router_update_lock);
}

// --------------------------------------------------------------------------------------------------------------
char *format_ip6_address(const ip6_address_t *ipaddr, char *buffer)
{
	SNPRINTF(buffer, 40, "%04x:%04x:%04x:%04x:%04x:%04x:%04x:%04x\r\n",
			ntohs(ipaddr->words[0]),
			ntohs(ipaddr->words[1]),
			ntohs(ipaddr->words[2]),
			ntohs(ipaddr->words[3]),
			ntohs(ipaddr->words[4]),
			ntohs(ipaddr->words[5]),
			ntohs(ipaddr->words[6]),
			ntohs(ipaddr->words[7]));
	return buffer;
}

void print_ip6_address(const ip6_address_t *ipaddr, const char *name)
{
	PRINTF("%s IPv6 Address = %04x:%04x:%04x:%04x:%04x:%04x:%04x:%04x\r\n", name,
			ntohs(ipaddr->words[0]),
			ntohs(ipaddr->words[1]),
			ntohs(ipaddr->words[2]),
			ntohs(ipaddr->words[3]),
			ntohs(ipaddr->words[4]),
			ntohs(ipaddr->words[5]),
			ntohs(ipaddr->words[6]),
			ntohs(ipaddr->words[7]));
}

void print_ipv6_prefix(const ip6_address_t *ipaddr, unsigned int length, const char *name)
{
	PRINTF("%s IPv6 Address = %04x:%04x:%04x:%04x:%04x:%04x:%04x:%04x/%d\r\n", name,
				ntohs(ipaddr->words[0]),
				ntohs(ipaddr->words[1]),
				ntohs(ipaddr->words[2]),
				ntohs(ipaddr->words[3]),
				ntohs(ipaddr->words[4]),
				ntohs(ipaddr->words[5]),
				ntohs(ipaddr->words[6]),
				ntohs(ipaddr->words[7]),
				length);
}

void print_ip6_header(ip6_header_t *header)
{
	uint32_t vtfl = ntohl(header->version_traffic_class_and_flow_label);
    PRINTF("IPv6 Header: Version=%u Traffic Class=%u, Flow label = %u\r\n",
    	  (vtfl & IP6_HEADER_VERSION_MASK) >> IP6_HEADER_VERSION_SHIFT,
		  (vtfl & IP6_HEADER_TRAFFIC_CLASS_MASK) >> IP6_HEADER_TRAFFIC_CLASS_SHIFT,
		  (vtfl & IP6_HEADER_FLOW_LABEL_MASK) >> IP6_HEADER_FLOW_LABEL_SHIFT);
    PRINTF("Payload length = %u, Next Header = 0x%02x, Hop Limit = %u\r\n",
    		ntohs(header->payload_length), header->next_header, header->hop_limit);
	print_ip6_address(&(header->source_ip), "Source     ");
	print_ip6_address(&(header->destination_ip), "Destination");
}
// --------------------------------------------------------------------------------------------------------------
// Compare two IPv6 addresses if they are equal.
int ip6address_equal(const ip6_address_t *addr1, const ip6_address_t *addr2)
{
	return (addr1->dwords[0] == addr2->dwords[0]) && (addr1->dwords[1] == addr2->dwords[1]) &&
		   (addr1->dwords[2] == addr2->dwords[2]) && (addr1->dwords[3] == addr2->dwords[3]);
}

// Check if an address starts with the solicited node multicast prefix.
int ipv6_check_solicited_node_multicast_prefix(const ip6_address_t *unicast_addr, const ip6_address_t *multicast_addr)
{
	return  (0 == memcmp(multicast_addr->bytes, solicited_node_multicast_prefix, sizeof(solicited_node_multicast_prefix))) &&
			(unicast_addr->bytes[13] == multicast_addr->bytes[13]) && (unicast_addr->bytes[14] == multicast_addr->bytes[14]) &&
			(unicast_addr->bytes[15] == multicast_addr->bytes[15]);
}
// --------------------------------------------------------------------------------------------------------------
// Create the corresponding MAC address for a multicast IPv6 address.
void ipv6_fill_multicast_mac_address(const ip6_address_t *multicast_ip, uint8_t *mac)
{
	mac[0] = 0x33;
	mac[1] = 0x33;
	mac[2] = multicast_ip->bytes[12];
	mac[3] = multicast_ip->bytes[13];
	mac[4] = multicast_ip->bytes[14];
	mac[5] = multicast_ip->bytes[15];
}
// --------------------------------------------------------------------------------------------------------------
// Reset (erase) the router configuration in the network configuration structure (which represents a network interface).
void ipv6_router_reset(ipv6_router_information_t *router)
{
	lock_ipv6_router_config();
		memset(router, 0, sizeof(ipv6_router_information_t));
		router->mtu = 1500;
		router->cur_hop_limit = 255;
		router->state_changed = 1;
	unlock_ipv6_router_config();
}
// --------------------------------------------------------------------------------------------------------------

// Create a basic IPV6 header (without options).
// Hop limit is passed to this function.
int create_ip6_header_with_parameters(const network_packet_info_t *np, ip6_header_t *oh, int payload_length, uint8_t hop_limit)
{
	uint32_t vtfl;
	memset(oh, 0, sizeof(ip6_header_t));
	vtfl = ((uint32_t)6) << IP6_HEADER_VERSION_SHIFT;
	oh->version_traffic_class_and_flow_label = htonl(vtfl);
	oh->source_ip = np->our_ip;
	// oh->source_ip = np->net->net_my_link_local_ip6_address;
	oh->destination_ip = np->peer_ip;
	oh->payload_length = htons(payload_length);
	oh->next_header = np->protocol;
	oh->hop_limit = hop_limit;
#if defined(NETWORK_VERBOSE_IP6)
	if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
	{
		PUTS("Created IPv6 Header.\r\n");
		print_ip6_header(oh);
	}
#endif
	//return sizeof(ip6_header_t) + payload_length;
	return sizeof(ip6_header_t);
}

// Create a basic IPV6 header (without options).
// Use the default hop limit.
int create_ip6_header(const network_packet_info_t *np, ip6_header_t *oh, int payload_length)
{
	return create_ip6_header_with_parameters(np, oh, payload_length, 0xFF);
}
// --------------------------------------------------------------------------------------------------------------

// When answering something that was sent to a multicast address use our address (link local)
// as the sender.
void adjust_ipv6_sender_address(network_packet_info_t *np)
{
	if (!np->is_unicast)
	{
#if defined(NETWORK_VERBOSE_IP6)
		if (0 != (network_verbose & (NETWORK_VERBOSE_IP6)))
		{
			PUTS("Input was multicast, changing our address to unicast.\r\n");
		}
#endif
		np->our_ip = *ipv6_choose_our_address(np->net, &(np->peer_ip));
	}
}
// --------------------------------------------------------------------------------------------------------------

// Given an IPv6 address create the corresponding solicited node multicast address.
void make_solicited_mode_multicast_address(ip6_address_t *solicited_node_multicast_address, const ip6_address_t *ipaddress)
{
	memcpy(solicited_node_multicast_address, &solicited_node_multicast_prefix, sizeof(solicited_node_multicast_prefix));
	solicited_node_multicast_address->bytes[13] = ipaddress->bytes[13];
	solicited_node_multicast_address->bytes[14] = ipaddress->bytes[14];
	solicited_node_multicast_address->bytes[15] = ipaddress->bytes[15];
#if defined(NETWORK_VERBOSE_IP6)
	if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
	{
		print_ip6_address(solicited_node_multicast_address, "Solicited node multicast address");
	}
#endif
}

// Process a UPD packet.
int process_udp_ipv6(network_packet_info_t *np, struct udp_header *header, int length, uint8_t *output, int output_length)
{
	int res = 0;
	int udp_length = ntohs(header->length);
	int header_length;
	np->our_port = ntohs(header->destination_port);
	np->peer_port = ntohs(header->source_port);

#if defined(NETWORK_VERBOSE_UDP)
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

	res = process_udp_datagram(np, (uint8_t *)(header + 1), length - sizeof(udp_header_t),
									output + sizeof(udp_header_t), output_length - sizeof(udp_header_t));

	if (NETWORK_ERROR_PORT_NOT_OPEN == res)
	{
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
		res = process_udp_socket_data(np, (uint8_t *)(header + 1), length - sizeof(udp_header_t),
									output + sizeof(udp_header_t), output_length - sizeof(udp_header_t));
		if (NETWORK_ERROR_PORT_NOT_OPEN == res)
		{
			return res;
		}
#else

		return NETWORK_ERROR_PORT_NOT_OPEN;
#endif
	}

	if (res > 0)
	{
#if defined(NETWORK_VERBOSE_UDP)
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

#if defined(NETWORK_ETHERNET_SUPPORTED)
// Return non-zero if it is a multicast address that we are interested in.
//
int ipv6_check_multicast_mac(const network_interface_t *net, const ethernet_mac_address_t *mac)
{
	if ((0x33 != mac->bytes[0]) || (0x33 != mac->bytes[1]))
	{
		return 0;
	}

	// Solicited node link-local multicast MAC address.
	if ((mac->bytes[2] == solicited_node_multicast_prefix[12]) &&
		(mac->bytes[3] == net->net_my_link_local_ip6_address.bytes[13]) &&
		(mac->bytes[4] == net->net_my_link_local_ip6_address.bytes[14]) &&
		(mac->bytes[5] == net->net_my_link_local_ip6_address.bytes[15]) )
	{
		return 1;
	}

	// All nodes link-local multicast MAC address.
	if ((mac->bytes[2] == ipv6_all_nodes_ll.bytes[12]) &&
		(mac->bytes[3] == ipv6_all_nodes_ll.bytes[13]) &&
		(mac->bytes[4] == ipv6_all_nodes_ll.bytes[14]) &&
		(mac->bytes[5] == ipv6_all_nodes_ll.bytes[15]) )
	{
		return 1;
	}

#if defined(NETWORK_MDNS_SUPPORT)
	// mDNS broadcast destination.
	if ((mac->bytes[2] == ipv6_mdns_ll.bytes[12]) &&
		(mac->bytes[3] == ipv6_mdns_ll.bytes[13]) &&
		(mac->bytes[4] == ipv6_mdns_ll.bytes[14]) &&
		(mac->bytes[5] == ipv6_mdns_ll.bytes[15]) )
	{
		return 1;
	}
#endif

	return 0;
}
#endif

// Process IPv6 option headers.
// This is really basic, basically mostly just skip over option headers so we can process packets that have such headers.
//
// Return value:
// 0 OK
// 1 Silently drop the packet.
// -1: Failed (let process_ipv6() send back an error.
int ipv6_process_options(network_packet_info_t *np, ip6_header_t *header, int *length, uint8_t **payload)
{
	ip6_options_header_t *opt;
	int opt_len, len, ix;
	uint8_t type, t;

	while ((IPv6_HEADER_HOP_BY_HOP_OPTIONS == np->protocol) || (IPv6_HEADER_DESTINATION_OPTIONS == np->protocol))
	{
#if defined(NETWORK_VERBOSE_IP6)
	if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
	{
		PRINTF("IPv6 Options header: %d\r\n", np->protocol);
	}
#endif
		opt = (ip6_options_header_t *)(*payload);
		opt_len = 8 * (opt->header_extension_length + 1);

		if (0 > (*length - opt_len)) // Options extend beyond the end of the packet.
		{
#if defined(NETWORK_VERBOSE_IP6)
			if (0 != (network_verbose & (NETWORK_VERBOSE_ERROR | NETWORK_VERBOSE_IP6)))
			{
				PUTS("Invalid IPv6 option length.\r\n");
			}
#endif
			return 1;	// Just drop the whole thing.
		}

#if defined(NETWORK_VERBOSE_IP6)
		if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
		{
			HEXDUMP(opt, opt_len);
		}
#endif
		ix = 0;

		while (ix < (opt_len - 2))
		{
			type = opt->options_and_padding[ix];
#if defined(NETWORK_VERBOSE_IP6)
			if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
			{
				PRINTF("Options type 0x%02x\r\n", type);
			}
#endif
			t = 0x03 & (type >> 6);
			switch(t) // From RFC8200
			{
				case 0:
					if (0 == type) // Padding
					{
						len = 1;
					}
					else
					{
						len = type = opt->options_and_padding[ix + 1] + 2;
						if (len > ((opt_len - 2) - ix))
						{
							return 1; // Ignore packet with malformed option.
						}
					}
					ix += len;
					break;
				case 1:
					return 1;
				case 2:
					return -1;	// **TODO** 2 and 3 should be distinguished.
				case 3:
					return -1;
			}
		}

		np->protocol = opt->next_header;
		*payload += opt_len;
		*length -= opt_len;
	}
	return 0;
}

// Process an IPv6 packet.
int process_ipv6(network_packet_info_t *np, ip6_header_t *header, int length, uint8_t *output, int output_length)
{
	int res = -1;
	int header_length = sizeof(ip6_header_t);
	int payload_length;
	uint8_t *payload = ((uint8_t *)header) + header_length;
	icmpv6_header_t *icmph;
	network_interface_t *net;
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
	uint16_t checksum;
#endif

	net = np->net;

	if (0 == net)
	{
#if defined(NETWORK_VERBOSE_IP6)
		if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
		{
			PRINTF("%s() 0 == net\r\n",__FUNCTION__);
		}
#endif
		return -1;
	}

	payload_length = ntohs(header->payload_length);

	if ((length - sizeof(ip6_header_t)) < payload_length)
	{
#if defined(NETWORK_VERBOSE_IP6)
		if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
		{
			PRINTF("IPv6 Packet is too short: payload_length (%u) >  (length (%u) - sizeof(ip6_header_t) (%u)\r\n", payload_length, length, sizeof(ip6_header_t));
		}
#endif
		return -1;
	}

#if defined(NETWORK_VERBOSE_IP6)
	if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
	{
		PUTS("IPv6 Packet\r\n");
		PUTS("Ready = "); PUTS(net->net_is_ipv6_ready ? "yes\r\n" : "no\r\n");
		print_ip6_header(header);
	}
#endif

	if (!net->net_is_ipv6_initialized)
	{
#if defined(NETWORK_VERBOSE_IP6)
		if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
		{
			PRINTF("%s() ipv6 is not initialized on this interface.\r\n",__FUNCTION__);
		}
#endif
		return -1;
	}

	np->is_unicast = (0xFF != header->destination_ip.bytes[0]);

	if (np->is_unicast)
	{
		res = ip6address_equal(&(net->net_my_link_local_ip6_address), &(header->destination_ip));
#if !defined(IPV6_LINK_LOCAL_ONLY)
		if (!res)
		{
			res =	net->net_ipv6_gateway.ipv6_slaac_address_ready &&
					ip6address_equal(&(net->net_ipv6_gateway.my_ipv6_slaac_address), &(header->destination_ip));
		}
#endif
	}
	else
	{
		res =	ipv6_check_solicited_node_multicast_prefix(&(net->net_my_link_local_ip6_address), &(header->destination_ip)) ||
				ip6address_equal(&ipv6_all_nodes_ll, &(header->destination_ip));
#if defined(NETWORK_MDNS_SUPPORT)
		if (!res)
		{
			res = ip6address_equal(&ipv6_mdns_ll, &(header->destination_ip));
		}
#endif
	}

	if (!res)
	{
#if defined(NETWORK_VERBOSE_IP6)
			if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
			{
				PUTS("Packet is not addressed to us.\r\n");
				print_ip6_header(header);
				//print_all_low_level_headers(net, np->buffer);
				//HEXDUMP(header, length);
			}
#endif
			return -1;
	}

	np->is_ipv6 = 1;
	np->protocol = header->next_header;
	np->payload_offset += sizeof(ip6_header_t);
	np->peer_ip = header->source_ip;
	np->our_ip  = header->destination_ip;

	if ((!net->net_is_ipv6_ready) && (IPv6_PROTOCOL_ICMP != np->protocol))
	{
#if defined(NETWORK_VERBOSE_IP6)
		if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
		{
			PRINTF("%s() Refusing non-ICMPv6 packet while still configuring interface.\r\n",__FUNCTION__);
		}
#endif
		// Interface is not up and the incoming packet is not an ICMP packet used during configuration.
		return -1;
	}

	res = ipv6_process_options(np, header, &payload_length, &payload);

	if (0 < res) // Something went wrong.
	{
#if defined(NETWORK_VERBOSE_IP6)
		if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
		{
			PRINTF("%s() failed to process options.\r\n",__FUNCTION__);
		}
#endif
		return -1; // We drop the packet.
	}

	res = 0;

	switch(np->protocol)
	{
	case IPv6_PROTOCOL_ICMP:
#if defined(NETWORK_VERBOSE_IP6)
		if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
		{
			PUTS("ICMPv6\r\n");
		}
#endif
		if (!net->net_is_ipv6_ready) // Interface is not ready, only allow certain message types.
		{
			if (ICMPv6_TYPE_NEIGHBOR_ADVERTISEMENT != ((icmpv6_header_t *)payload)->type)
			{
				return -1;
			}
		}
		res = process_icmpv6(np, (icmpv6_header_t *)payload,
								payload_length,
								header->hop_limit,
								output + net->net_ip6_header_size,
								output_length - net->net_ip6_header_size);

		break;

#if defined(NETWORK_TCP_SUPPORTED)
		case IP_PROTOCOL_TCP:
#if defined(NETWORK_VERBOSE_IP6)
			if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
			{
				PUTS("TCP coming over IPv6\r\n");
			}
#endif
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
			if (0 == (NET_OFFLOAD_CHECKSUM_TCP_IPV6 & net->net_offload_checksum))
			{
				checksum = calculate_tcp_checksum_ipv6(header, (tcp_segment_header_t *)payload);
				//PRINTF("IPv6 TCP Checksum (calculated) = %04x from header = %04x\r\n", checksum, ((tcp_segment_header_t *)payload)->checksum);
				if (0 != checksum)
				{
#if defined(NETWORK_VERBOSE_CHECKSUM)
					if (0 != (network_verbose & NETWORK_VERBOSE_CHECKSUM))
					{
						PUTS("IPv6 TCP Checksum incorrect.\r\n");
					}
#endif
					return -1;
				}
			}
#endif	// defined(NETWORK_SOFTWARE_CHECKSUMS)
			res = process_tcp(np, (tcp_segment_header_t *)payload,
						payload_length,
						output + net->net_ip6_header_size,
						output_length - net->net_ip6_header_size);
			break;
#endif
		case IP_PROTOCOL_UDP:
#if defined(NETWORK_VERBOSE_IP6)
			if (0 != (network_verbose & NETWORK_VERBOSE_IP6))
			{
				PUTS("UDP coming over IPv6\r\n");
			}
#endif
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
			if (0 == (NET_OFFLOAD_CHECKSUM_UDP_IPV6 & net->net_offload_checksum))
			{
				checksum = calculate_udp_checksum_ipv6(header, (udp_header_t *)payload);
				if (0 != checksum)
				{
#if defined(NETWORK_VERBOSE_CHECKSUM)
					if (0 != (network_verbose & NETWORK_VERBOSE_CHECKSUM))
					{
						PUTS("IPv6 UDP Checksum incorrect.\r\n");
					}
#endif
					return -1;
				}
			}
#endif	// defined(NETWORK_SOFTWARE_CHECKSUMS)
			res = process_udp_ipv6(np, (struct udp_header *)payload,
						payload_length,
						output + net->net_ip6_header_size,
						output_length - net->net_ip6_header_size);
			if ((NETWORK_ERROR_PORT_NOT_OPEN == res) && (np->is_unicast)) // No open port, and it wasn't a broadcast.
			{
				memcpy(output + net->net_ip6_header_size + sizeof(icmp_header_t), header, 64);
				icmph = (icmpv6_header_t *)(output + net->net_ip6_header_size);
				icmph->type = ICMPv6_TYPE_DESTINATION_UNREACHABLE;
				icmph->code = ICMPv6_CODE_PORT_UNREACHABLE;
				icmph->some_stuff = 0; // Dummy.
				icmph->checksum = 0; // To be filled by hardware.
				np->protocol = IPv6_PROTOCOL_ICMP;
				res = sizeof(icmp_header_t) + 64;
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
				if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV6 & net->net_offload_checksum))
				{
					set_icmpv6_checksum(np, icmph, res);
				}
#endif
			}
			break;

		default:
			if (np->is_unicast) // Not a broadcast.
			{
				memcpy(output + net->net_ip6_header_size + sizeof(icmp_header_t), header, 64);
				icmph = (icmp_header_t *)(output + net->net_ip6_header_size);
				icmph->type = ICMPv6_TYPE_PARAMETER_PROBLEM;
				icmph->code = ICMPv6_CODE_UNRECOGNIZED_NEXT_HEADER; // We don't do this protocol.
				icmph->some_stuff = 0; // Dummy.
				icmph->checksum = 0; // To be filled by hardware.
				np->protocol = IPv6_PROTOCOL_ICMP;
				res = sizeof(icmp_header_t) + 64;
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
				if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV6 & net->net_offload_checksum))
				{
					set_icmpv6_checksum(np, icmph, res);
				}
#endif
			}
			else
			{
				res = -1;
			}
			break;
	}

	// PRINTF("%s res= %d\r\n", __FUNCTION__, res);

	if (0 < res)
	{
		adjust_ipv6_sender_address(np);
		res += create_ip6_header(np, (ip6_header_t *)output, res);
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
		switch(np->protocol)
		{
			case IP_PROTOCOL_UDP:
				if (0 == (NET_OFFLOAD_CHECKSUM_UDP_IPV6 & net->net_offload_checksum))
				{
					((udp_header_t *)(output + net->net_ip6_header_size))->checksum =
					calculate_udp_checksum_ipv6((ip6_header_t *)output, (udp_header_t *)(output + net->net_ip6_header_size));
				}
				break;
#if defined(NETWORK_TCP_SUPPORTED)
			case IP_PROTOCOL_TCP:
				if (0 == (NET_OFFLOAD_CHECKSUM_TCP_IPV6 & net->net_offload_checksum))
				{
					((tcp_segment_header_t *)(output + net->net_ip6_header_size))->checksum =
					calculate_tcp_checksum_ipv6((ip6_header_t *)output, (tcp_segment_header_t *)(output + net->net_ip6_header_size));
				}
				break;
#endif
			default:
				break;
		}
#endif
//		return res;
	}
	return res;
}
// --------------------------------------------------------------------------------------------------------------
void tst_req(network_interface_t *net)
{
  //ip6_address_t ip = {{ 0xfe, 0x80, 0, 0, 0, 0, 0, 0, 0x19, 0x23, 0x6d, 0x8a, 0xdc, 0x18, 0x6d, 0x87 }};
  ip6_address_t ip =   {{ 0xfe, 0x80, 0, 0, 0, 0, 0, 0, 0x44, 0xeb, 0x5e, 0xd2, 0xf8, 0xe8, 0xe9, 0x9b }};
  send_ipv6_request_for_hw_address(net, &(net->net_my_link_local_ip6_address), &ip);
}
// --------------------------------------------------------------------------------------------------------------
// Periodic function to deal with our Link Local address.
// Called periodically from the low level network stuff in the interface.
void ipv6_pediodic_ll(network_interface_t *net)
{
	if (net->net_ipv6_link_local_address_ready || net->net_ipv6_link_local_address_is_duplicate)
	{
		//PRINTF("ready = %u duplicate=%u\r\n", net->net_is_ipv6_ready, net->net_ipv6_address_is_duplicate);
		return;
	}

	if (net->net_ipv6_retransmit_count)
	{
		if (0 <= send_ipv6_dad_probe(net, &net->net_my_link_local_ip6_address))
		{
			net->ipv6_last_transmit = OS_SYS_GET_TIME_TICKS();
			net->net_ipv6_retransmit_count--;
		}
	}
	else
	{
		if (!net->net_ipv6_link_local_address_is_duplicate)
		{
			net->net_ipv6_link_local_address_ready = 1;
			net->net_is_ipv6_ready = 1;
			net->net_ipv6_mld_request = 1;
			net->net_ipv6_gateway.state_changed = 1;
#if defined(NETWORK_MDNS_SUPPORT)
			mdns_network_interface_event(net);
#endif
			PUTS("IPv6 Link Local Address is ready.\r\n");
			print_ip6_address(&net->net_my_link_local_ip6_address, "My IPv6 link local");
		}
	}
}

#if !defined(IPV6_LINK_LOCAL_ONLY)
// Periodic function to deal with router configuration.
// Called periodically from the low level network stuff in the interface.
void ipv6_periodic_router(network_interface_t *net)
{

	OS_SYS_Time t;

	//PUTC(net->net_ipv6_gateway.is_valid ? 'V' : 'I');

	if (net->net_is_ipv6_ready && net->net_ipv6_gateway.is_valid)
	{
		t = OS_SYS_GET_TIME_TICKS() - net->net_ipv6_gateway.timestamp;
		if ((OS_SYS_TICKS_TO_SECONDS(t)) > net->net_ipv6_gateway.router_lifetime)
		{
			if (!net->net_ipv6_gateway.is_stale)
			{
				net->net_ipv6_retransmit_count = IPV6_MAX_MULTICAST_SOLICIT;
				net->net_ipv6_gateway.is_stale = 1;
				net->net_ipv6_gateway.state_changed = 1;
			}
		}
		else
		{
			if (net->net_ipv6_gateway.is_stale)
			{
				net->net_ipv6_gateway.state_changed = 1;
			}
			net->net_ipv6_gateway.solicitations_sent_since_last_advertisement = 0;
			net->net_ipv6_gateway.is_stale = 0;
		}
	}

	if (!net->net_is_ipv6_ready || (net->net_ipv6_gateway.is_valid && !net->net_ipv6_gateway.is_stale))
	{
		return;
	}

	if (IPV6_MAX_MULTICAST_SOLICIT <= net->net_ipv6_gateway.solicitations_sent_since_last_advertisement)
	{
		//if (net->net_ipv6_gateway.is_stale)
		//{
			// ipv6_router_reset(&(net->net_ipv6_gateway));
		//}
		return;
	}

	if (net->net_ipv6_retransmit_count)
	{
		if (0 <= send_icmpv6_router_solicitation(net))
		{
			net->net_ipv6_gateway.solicitations_sent_since_last_advertisement++;
			net->ipv6_last_transmit = OS_SYS_GET_TIME_TICKS();
			net->net_ipv6_retransmit_count--;
		}
	}

	// This is the same check as above, but we have incremented the number of solicitations in between.
	// So if this is true the state of the internal machine has in fact changed.
	if (IPV6_MAX_MULTICAST_SOLICIT <= net->net_ipv6_gateway.solicitations_sent_since_last_advertisement)
	{
		net->net_ipv6_gateway.state_changed = 1;
	}
}

// Periodic function to deal with our IPv6 address from SLAAC.
// Called periodically from the low level network stuff in the interface.
void ipv6_periodic_slaac(network_interface_t *net)
{

	//PUTC(net->net_ipv6_gateway.ipv6_slaac_address_is_set ? 'S':'U');

	if (net->net_ipv6_gateway.ipv6_slaac_address_ready || net->net_ipv6_gateway.ipv6_slaac_address_is_duplicate)
	{
		return;
	}

	if  (!net->net_ipv6_gateway.ipv6_slaac_address_is_set)
	{
		return;
	}

	if (net->net_ipv6_retransmit_count)
	{
		if (0 <= send_ipv6_dad_probe(net, &net->net_ipv6_gateway.my_ipv6_slaac_address))
		{
			net->ipv6_last_transmit = OS_SYS_GET_TIME_TICKS();
			net->net_ipv6_retransmit_count--;
		}
	}
	else
	{
		if (!net->net_ipv6_gateway.ipv6_slaac_address_is_duplicate)
		{
			PUTS("SLAAC Ready\r\n");
			print_ip6_address(&(net->net_ipv6_gateway.my_ipv6_slaac_address), "My SLAAC");
			net->net_ipv6_gateway.ipv6_slaac_address_ready = 1;
			net->net_ipv6_mld_request = 1;
			net->net_ipv6_gateway.state_changed = 1;
#if defined(ANNOUNCE_SLAAC_ADDRESS)
			announce_our_ipv6_address(net, 1);
#endif
#if defined(NETWORK_MDNS_SUPPORT)
			mdns_network_interface_event(net);
#endif
		}
	}
}
#endif

// Periodic function, the entry point that is called periodically from the low level network stuff in the interface.
// It calls the previous periodic functions.
void ipv6_periodic(network_interface_t *net)
{
	OS_SYS_Time t, dt;
	uint32_t delta_ms;

	t = OS_SYS_GET_TIME_TICKS();
	dt = t - net->ipv6_last_transmit;
	delta_ms = OS_SYS_TICKS_TO_MS(dt);

	if (delta_ms >= IPV6_RETRANS_TIMER_MS)
	{
		if (net->net_ipv6_gateway.state_changed)
		{
			lock_ipv6_router_config();
				net->net_ipv6_gateway.state_changed = 0;
				net->net_ipv6_retransmit_count = IPV6_MAX_MULTICAST_SOLICIT;
			unlock_ipv6_router_config();
		}

		if (net->net_ipv6_link_local_address_ready && net->net_ipv6_mld_request)
		{
			net->net_ipv6_mld_request = 0;
			if ((0 == send_icmpv6_mld_report(net, 1)) && (0 == send_icmpv6_mld_report(net, 2)))
			{
				net->ipv6_last_transmit = OS_SYS_GET_TIME_TICKS();
			}
		}

		ipv6_pediodic_ll(net);

#if !defined(IPV6_LINK_LOCAL_ONLY)
		lock_ipv6_router_config();
			ipv6_periodic_router(net);
		unlock_ipv6_router_config();

		lock_ipv6_router_config();
			ipv6_periodic_slaac(net);
		unlock_ipv6_router_config();
#endif
	}
}
// --------------------------------------------------------------------------------------------------------------
// Maximum Datagram Data Size for IPv6.
uint16_t network_MDDS6(network_interface_t *net)
{
	return net->net_mtu - net->net_ip6_header_size;
}
// --------------------------------------------------------------------------------------------------------------
int is_ip6_address_ours(const network_interface_t *net, const ip6_address_t *address)
{
	if (net->net_is_ipv6_ready && ip6address_equal(&(net->net_my_link_local_ip6_address), address))
	{
		return 1;
	}
#if !defined(IPV6_LINK_LOCAL_ONLY)
	else if (net->net_ipv6_gateway.is_valid && net->net_ipv6_gateway.ipv6_slaac_address_ready)
	{
		return ip6address_equal(&(net->net_ipv6_gateway.my_ipv6_slaac_address), address);
	}
#endif
	return 0;
}
// --------------------------------------------------------------------------------------------------------------
// Initialize data for the IPv6 machinery.
int ipv6_init_interface(network_interface_t *net)
{
	net->net_ip6_header_size = sizeof(ip6_header_t);

	memset(&net->net_my_link_local_ip6_address, 0, sizeof(ip6_address_t));

	net->net_my_link_local_ip6_address.bytes[0] = 0xFE;
	net->net_my_link_local_ip6_address.bytes[1] = 0x80;
	net->net_my_link_local_ip6_address.bytes[2] = 0x00;
	net->net_my_link_local_ip6_address.bytes[3] = 0x00;
	net->net_my_link_local_ip6_address.bytes[4] = 0x00;
	net->net_my_link_local_ip6_address.bytes[5] = 0x00;
	net->net_my_link_local_ip6_address.bytes[6] = 0x00;
	net->net_my_link_local_ip6_address.bytes[7] = 0x00;

#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		net->net_my_link_local_ip6_address.bytes[8]  = net->net_my_hw_addr.bytes[0] ^ 0x02;
		net->net_my_link_local_ip6_address.bytes[9]  = net->net_my_hw_addr.bytes[1];
		net->net_my_link_local_ip6_address.bytes[10] = net->net_my_hw_addr.bytes[2];
		net->net_my_link_local_ip6_address.bytes[11] = 0xFF;
		net->net_my_link_local_ip6_address.bytes[12] = 0xFE;
		net->net_my_link_local_ip6_address.bytes[13] = net->net_my_hw_addr.bytes[3];
		net->net_my_link_local_ip6_address.bytes[14] = net->net_my_hw_addr.bytes[4];
		net->net_my_link_local_ip6_address.bytes[15] = net->net_my_hw_addr.bytes[5];
	}
#endif

#if defined(NETWORK_PPP_SUPPORTED)
	if (NetIF_PPP == net->interface_type)
	{
		net->net_my_link_local_ip6_address.bytes[8]  = ((ppp_state_t *)net->device)->our_interface_id[0];
		net->net_my_link_local_ip6_address.bytes[9]  = ((ppp_state_t *)net->device)->our_interface_id[1];
		net->net_my_link_local_ip6_address.bytes[10] = ((ppp_state_t *)net->device)->our_interface_id[2];
		net->net_my_link_local_ip6_address.bytes[11] = ((ppp_state_t *)net->device)->our_interface_id[3];
		net->net_my_link_local_ip6_address.bytes[12] = ((ppp_state_t *)net->device)->our_interface_id[4];
		net->net_my_link_local_ip6_address.bytes[13] = ((ppp_state_t *)net->device)->our_interface_id[5];
		net->net_my_link_local_ip6_address.bytes[14] = ((ppp_state_t *)net->device)->our_interface_id[6];
		net->net_my_link_local_ip6_address.bytes[15] = ((ppp_state_t *)net->device)->our_interface_id[7];
	}
#endif

	if ((NetIF_Ethernet != net->interface_type) && (NetIF_PPP != net->interface_type) && (NetIF_Local != net->interface_type))
	{
		PRINTF("Incompatible network interface %d\r\n", net->interface_type);
		return -1;
	}

	print_ip6_address(&net->net_my_link_local_ip6_address, "My IPv6 link local");

	print_ip6_address(&ipv6_all_nodes_ll, "IPv6 All Nodes (link-local)");
	print_ip6_address(&ipv6_all_routers_ll, "IPv6 All Routers (link-local)");

#if defined(NETWORK_VERBOSE)
	//network_verbose |= NETWORK_VERBOSE_ETHERNET;
	//network_verbose |= NETWORK_VERBOSE_TCP_TRAFFIC;
	//network_verbose = ~0;
	//network_verbose |= NETWORK_VERBOSE_ICMPv6;
#endif


	ipv6_router_reset(&(net->net_ipv6_gateway));

	//tst_req(net);
	//ipv6_last_transmit = OS_SYS_GET_TIME_TICKS();

	net->net_ipv6_retransmit_count = IPV6_MAX_MULTICAST_SOLICIT;
	net->ipv6_last_transmit = 0;
	net->net_is_ipv6_initialized = 1;
	return 0;
}

int ipv6_init(void)
{
	OS_SYS_CREATESEMAPHORE(ipv6_router_update_lock, 1);
	ipv6_routing_init();
	return 0;
}
#endif // defined(NETWORK_IPV6_SUPPORTED)

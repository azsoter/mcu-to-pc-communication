/*
* network.c
*
*  Created on: Oct 10, 2020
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

#include <network_config.h>

#if !defined(NETWORK_IPV6_SUPPORTED) && !defined(NETWORK_IPV4_SUPPORTED)
#error At least one of IPv6 and IPv4 must be supported.
#endif

#include <string.h>
#include <network.h>
#include <ethernet.h>
#include <ipv6.h>
#include <ipv4.h>
#include <arp_tables.h>
#include <formatted_printing.h>
#include <printing.h>

#if defined(NETWORK_TCP_SUPPORTED) || defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
#include <tl_xmit_buffer.h>
#endif

#if defined(NETWORK_TCP_SUPPORTED)
#include <tcp.h>
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
#include <udp_api.h>
#endif

#if defined(NETWORK_DNS_SUPPORT)
#include <dns.h>
#endif


#if defined(CONFIG_INCLUDE_OUTGOING_PING)
#include <ping.h>
#endif

#if defined(NETWORK_VERBOSE)

//uint32_t network_verbose = NETWORK_VERBOSE_ERROR | NETWORK_VERBOSE_IP4 | NETWORK_VERBOSE_ARP | NETWORK_VERBOSE_ETHERNET | NETWORK_VERBOSE_DHCP;
//uint32_t network_verbose = NETWORK_VERBOSE_DATAGRAM | NETWORK_VERBOSE_UDP | NETWORK_VERBOSE_IP6 | NETWORK_VERBOSE_IP4 | NETWORK_VERBOSE_ERROR;
//uint32_t network_verbose = NETWORK_VERBOSE_ERROR | NETWORK_VERBOSE_TCP_OUTPUT;
uint32_t network_verbose = NETWORK_VERBOSE_ERROR; //  | NETWORK_VERBOSE_ICMPv6;

#endif

struct network_statistics NetStats;
// ------------------------------------ Printing ----------------------------------------------------
#if defined(NETWORK_IPV6_SUPPORTED)
void print_any_ip_address(const ip_address_t *ipaddr, const char *name)
{
#if defined(NETWORK_IPV4_SUPPORTED)
	if (!is_ip_address_ipv6(ipaddr))
	{
		print_ip4_address(ntohl(ipaddr->dwords[3]), name);
		return;
	}
#endif
	print_ip6_address(ipaddr, name);
}

char *format_ip_address(const ip_address_t *ipaddr, char *buffer)
{
#if defined(NETWORK_IPV4_SUPPORTED)
	if (!is_ip_address_ipv6(ipaddr))
	{
		return format_ip4_address(ntohl(ipaddr->dwords[3]), buffer);
	}
#endif
	return format_ip6_address(ipaddr, buffer);
}
#else
void print_any_ip_address(const ip_address_t *ipaddr, const char *name)
{
	print_ip4_address(*ipaddr, name);
}

char *format_ip_address(const ip_address_t *ipaddr, char *buffer)
{
	return format_ip4_address(*ipaddr, buffer);
}
#endif

#if defined(NETWORK_VERBOSE)
void print_mac_address(const uint8_t *mac, const char *name)
{
	PRINTF("%s MAC Address: %02x:%02x:%02x:%02x:%02x:%02x\r\n", name, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

void print_udp_header(struct udp_header *udph)
{
	PRINTF("UDP Source port = %d\r\n", ntohs(udph->source_port));
	PRINTF("UDP Destination port = %d\r\n", ntohs(udph->destination_port));
	PRINTF("UDP Length = %d UDP Checksum : 0x%04x\r\n", ntohs(udph->length), ntohs(udph->checksum));
}

void print_all_low_level_headers(const network_interface_t *net, uint8_t *p)
{
	/** TODO : Need to take into account any possible options where appropriate. **/
	ethernet_header_t *eh = (ethernet_header_t *)p;
	ip4_header_t *ip4h = (ip4_header_t *)(p + net->net_hw_header_size);
#if defined(NETWORK_IPV6_SUPPORTED)
	ip6_header_t *ip6h = (ip6_header_t *)ip4h;
#endif
	udp_header_t *udph;
	uint8_t protocol = 0;
#if defined(NETWORK_TCP_SUPPORTED)
	tcp_segment_header_t *tcph;
#endif

#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		print_ethernet_header(p);


#if defined(NETWORK_IPV4_SUPPORTED)
		if (ETHERTYPE_ARP == ntohs(eh->ethertype))
		{
			print_arp_packet((struct etharp_header *)(eh + 1));
			return;
		}
#endif
	}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	if (((NetIF_Ethernet == net->interface_type) && (ETHERTYPE_IPV6 == ntohs(eh->ethertype))) || ((NetIF_PPP == net->interface_type) && (0x60 == (p[0] & 0xf0))))
	{
		print_ip6_header(ip6h);
		protocol = ip6h->next_header;
		udph = (udp_header_t *)(ip6h + 1);
	}
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
	if (((NetIF_Ethernet == net->interface_type) && (ETHERTYPE_IP == ntohs(eh->ethertype))) || ((NetIF_PPP == net->interface_type) && (0x40 == (p[0] & 0xf0))))
	{
		print_ip4_header(ip4h);
		protocol = ip4h->protocol;
		udph = (udp_header_t *)(ip4h + 1);
	}
#endif

	switch(protocol)
	{
	case IP_PROTOCOL_UDP:
		print_udp_header(udph);
		break;

#if defined(NETWORK_TCP_SUPPORTED)
	case IP_PROTOCOL_TCP:
		tcph = (tcp_segment_header_t *)udph;
		print_tcp_segment_header(tcph, "TCP");
		break;
#endif

	case IP4_PROTOCOL_ICMP:
		break;

#if defined(NETWORK_IPV6_SUPPORTED)
	case IPv6_PROTOCOL_ICMP:
		break;
#endif
	default:
		break;
	}
}
#endif
// --------------------------------------------------------------------------------------------------
// Returns non-zero if the IP address is a loopback address.
int is_loopback_address(const ip_address_t *ip)
{
#if defined(NETWORK_IPV6_SUPPORTED)
	if ((0 == ip->dwords[0]) && (0 == ip->dwords[1]) && (0 == ip->dwords[2]))
	{
		//PUTS("is_loopback_address(), zeroes OK\r\n");
		if (1 == ntohl(ip->dwords[3])) // ::1
		{
			return 1;
		}
	}
#if defined(NETWORK_IPV4_SUPPORTED)
	if ((IPV4_INSIDE_IPV6_0 == ip->dwords[0]) && (IPV4_INSIDE_IPV6_1 == ip->dwords[1]) && (IPV4_INSIDE_IPV6_2 == ip->dwords[2]))
	{
		//PRINTF("ip = 0x%08x\r\n", ntohl(ip->dwords[3]));
		return (0x7F000000 == (ntohl(ip->dwords[3]) & 0xFF000000)); // 127.x.x.x stored inside an IPv6 address structure.
	}
#endif
	//PUTS("is_loopback_address(), zeroes NOT OK\r\n");
	//print_ip_address(*ip, "Check");
	return 0;
#elif defined(NETWORK_IPV4_SUPPORTED)
	return (0x7F000000 == (*ip & 0xFF000000));
#else
	return 0;
#endif
}
#if defined(NETWORK_IPV6_SUPPORTED)
// Check if an address in the internal format is an IPv6 address.
//
int is_ip_address_ipv6(const ip_address_t *ipaddr)
{
#if defined(NETWORK_IPV4_SUPPORTED)
#if 0 == IPV4_INSIDE_IPV6_2
	if ((IPV4_INSIDE_IPV6_0 == ipaddr->dwords[0]) && (IPV4_INSIDE_IPV6_1 == ipaddr->dwords[1]) && (IPV4_INSIDE_IPV6_2 == ipaddr->dwords[2]) && (0 != ipaddr->bytes[12]))
#else
		if ((IPV4_INSIDE_IPV6_0 == ipaddr->dwords[0]) && (IPV4_INSIDE_IPV6_1 == ipaddr->dwords[1]) && (IPV4_INSIDE_IPV6_2 == ipaddr->dwords[2]))
#endif
	{
		return 0; // This is how we represent IPv4 addresses in the combined structure.
	}
#endif
	return 1; // All the rest is IPv6.
}

int is_ip_address_ipv6_link_local(const ip_address_t *ipaddr)
{
	if ((0xfe == ipaddr->bytes[0]) && (0x80 == (0xc0 & ipaddr->bytes[1])))
	{
		return 1;
	}
	return 0;
}
#else
int is_ip_address_ipv6(const ip_address_t *ipaddr)
{
	return 0; // If IPv6 is not supported then we don't actually have IPv6 addresses.
}

int is_ip_address_ipv6_limk_local(const ip_address_t *ipaddr)
{
	return 0;
}
#endif
// --------------------------------------------------------------------------------------------------
int create_udp_header(const network_packet_info_t *np, struct udp_header *oh, uint16_t length)
{
	oh->source_port = htons(np->our_port);
	oh->destination_port = htons(np->peer_port);
	oh->length = htons(length);
	oh->checksum = 0; // Will be filled by hardware, or by software later.
	return sizeof(udp_header_t);
}
// ------------------------------------------------------------------------------------------
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
void set_icmp_checksum(icmp_header_t *header, int length)
{
	uint16_t checksum;
	header->checksum = 0;
	checksum = in_checksum((uint8_t *)header, length);
#if defined(NETWORK_VERBOSE_ICMP)
	if (0 != (network_verbose & NETWORK_VERBOSE_ICMP))
	{
		PRINTF("Calculated ICMP Checksum = 0x%04x\r\n", checksum);
	}
#endif
	header->checksum = checksum;
}
#endif

#if defined(NETWORK_SOFTWARE_CHECKSUMS) && defined(NETWORK_IPV4_SUPPORTED)
uint16_t calculate_udp_checksum_ipv4(ip4_header_t *ih, udp_header_t *udp)
{
	uint32_t sum;
	uint16_t checksum;

	if (IP_PROTOCOL_UDP != ih->protocol)
	{
#if defined(NETWORK_VERBOSE_ERROR)
		if (0 != (network_verbose & NETWORK_VERBOSE_ERROR))
		{
			PRINTF("ERROR: Not a UDP Packet. Protocol = %u\r\n", ih->protocol);
		}
#endif
		return 0; // We don't care, the packet is ruined anyway.
	}

	sum = htons(IP_PROTOCOL_UDP);
	sum += ((ih->source_ip >> 16) & 0xFFFF);
	sum += (ih->source_ip & 0xFFFF);
	sum += ((ih->destination_ip >> 16) & 0xFFFF);
	sum += (ih->destination_ip & 0xFFFF);
	sum += udp->length;

    // Fold 32-bit sum to 16 bits.
	while (sum>>16)
	{
		sum = (sum & 0xFFFF) + (sum >> 16);
	}

	//checksum = in_checksum_acc((uint16_t)(0xFFFF & sum), (uint8_t *)(udp + 1), udp->length - sizeof(udp_header_t));
	checksum = in_checksum_acc((uint16_t)(0xFFFF & sum), (uint8_t *)udp, ntohs(udp->length));
	return checksum;
}
#endif

#if defined(NETWORK_SOFTWARE_CHECKSUMS) && defined(NETWORK_IPV4_SUPPORTED) && defined(NETWORK_TCP_SUPPORTED)
uint16_t calculate_tcp_checksum_ipv4(ip4_header_t *ih, tcp_segment_header_t *tcph)
{
	uint32_t sum;
	uint16_t checksum;
	uint16_t tcp_length;

	if (IP_PROTOCOL_TCP != ih->protocol)
	{
#if defined(NETWORK_VERBOSE_ERROR)
		if (0 != (network_verbose & NETWORK_VERBOSE_ERROR))
		{
			PRINTF("ERROR: Not a TCP Packet. Protocol = %u\r\n", ih->protocol);
		}
#endif
		return 0; // We don't care, the packet is ruined anyway.
	}

	tcp_length = ntohs(ih->total_length) - ((char *)tcph - (char *)ih);

	sum = htons(IP_PROTOCOL_TCP);
	sum += ((ih->source_ip >> 16) & 0xFFFF);
	sum += (ih->source_ip & 0xFFFF);
	sum += ((ih->destination_ip >> 16) & 0xFFFF);
	sum += (ih->destination_ip & 0xFFFF);
	sum += htons(tcp_length);

    // Fold 32-bit sum to 16 bits.
	while (sum>>16)
	{
		sum = (sum & 0xFFFF) + (sum >> 16);
	}

	checksum = in_checksum_acc((uint16_t)(0xFFFF & sum), (uint8_t *)tcph, tcp_length);
	return checksum;
}
#endif

#if defined(NETWORK_SOFTWARE_CHECKSUMS) && defined(NETWORK_IPV6_SUPPORTED)
uint16_t calculate_udp_checksum_ipv6(ip6_header_t *ih, udp_header_t *udp)
{
	uint32_t sum;
	uint16_t checksum;
	int i;

	if (IP_PROTOCOL_UDP != ih->next_header)
	{
#if defined(NETWORK_VERBOSE_ERROR)
		if (0 != (network_verbose & NETWORK_VERBOSE_ERROR))
		{
			PRINTF("ERROR: Not a UDP Packet. Protocol = %u\r\n", ih->next_header);
		}
#endif
		return 0; // We don't care, the packet is ruined anyway.
	}

	sum = htons(IP_PROTOCOL_UDP);

	for (i = 0; i < 8; i++)
	{
		sum += ih->source_ip.words[i];
		sum += ih->destination_ip.words[i];
	}

	sum += udp->length;

    // Fold 32-bit sum to 16 bits.
	while (sum>>16)
	{
		sum = (sum & 0xFFFF) + (sum >> 16);
	}

	checksum = in_checksum_acc((uint16_t)(0xFFFF & sum), (uint8_t *)udp, ntohs(udp->length));
	return checksum;
}
#endif

#if defined(NETWORK_SOFTWARE_CHECKSUMS) && defined(NETWORK_IPV6_SUPPORTED) && defined(NETWORK_TCP_SUPPORTED)
uint16_t calculate_tcp_checksum_ipv6(ip6_header_t *ih, tcp_segment_header_t *tcph)
{
	uint32_t sum;
	uint16_t checksum;
	uint16_t tcp_length;
	int i;

	if (IP_PROTOCOL_TCP != ih->next_header)
	{
#if defined(NETWORK_VERBOSE_ERROR)
		if (0 != (network_verbose & NETWORK_VERBOSE_ERROR))
		{
			PRINTF("ERROR: Not a TCP Packet. Protocol = %u\r\n", ih->next_header);
		}
#endif
		return 0; // We don't care, the packet is ruined anyway.
	}

	tcp_length = (uint16_t)((((char *)(ih + 1)) +  ntohs(ih->payload_length)) - (char *)tcph);
	// PRINTF("%s: tcp_length = %d, payload_length = %d\r\n", __FUNCTION__, tcp_length, ntohs(ih->payload_length));

	sum = htons(IP_PROTOCOL_TCP);

	for (i = 0; i < 8; i++)
	{
		sum += ih->source_ip.words[i];
		sum += ih->destination_ip.words[i];
	}

	sum += htons(tcp_length);

    // Fold 32-bit sum to 16 bits.
	while (sum>>16)
	{
		sum = (sum & 0xFFFF) + (sum >> 16);
	}

	checksum = in_checksum_acc((uint16_t)(0xFFFF & sum), (uint8_t *)tcph, tcp_length);
	return checksum;
}
#endif

// ---------------------------------------------------------------------------------------------------------
uint16_t network_MDDS(network_packet_info_t *np)
{
#if defined(NETWORK_IPV6_SUPPORTED) && defined(NETWORK_IPV4_SUPPORTED)
	if (np->is_ipv6)
	{
#endif
#if defined(NETWORK_IPV6_SUPPORTED)
		return network_MDDS6(np->net);
#endif
#if defined(NETWORK_IPV6_SUPPORTED) && defined(NETWORK_IPV4_SUPPORTED)
	}
#endif
#if defined(NETWORK_IPV4_SUPPORTED)
	return network_MDDS4(np->net);
#endif
}

int add_ip_and_hardware_headers(uint8_t *buffer, network_packet_info_t *np, uint16_t length)
{
	int res;
	const network_interface_t *net;
#if defined(NETWORK_IPV4_SUPPORTED)
	ip4_header_t *ip4h;
#endif
#if defined(NETWORK_IPV6_SUPPORTED)
	ip6_header_t *ip6h;
#endif
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
	uint8_t *proto_header;
#endif
	net = np->net;

	OS_SYS_ASSERT(0 != net); // Sanity check.

#if defined(NETWORK_IPV6_SUPPORTED)
	if (np->is_ipv6)
	{
		ip6h = (ip6_header_t *)(buffer + np->net->net_hw_header_size);;
		res = create_ip6_header(np, ip6h, length);
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
		proto_header = buffer + net->net_hw_header_size + net->net_ip6_header_size;
		switch(np->protocol)
		{
			case IP_PROTOCOL_UDP:
				if (0 == (NET_OFFLOAD_CHECKSUM_UDP_IPV6 & net->net_offload_checksum))
				{
					((udp_header_t *)proto_header)->checksum = calculate_udp_checksum_ipv6(ip6h, (udp_header_t *)proto_header);
				}
				break;

#if defined(NETWORK_TCP_SUPPORTED)
			case IP_PROTOCOL_TCP:
				if (0 == (NET_OFFLOAD_CHECKSUM_TCP_IPV6 & net->net_offload_checksum))
				{
					((tcp_segment_header_t *)proto_header)->checksum = calculate_tcp_checksum_ipv6(ip6h, (tcp_segment_header_t *)proto_header);
				}
				break;
#endif
			default:
				break;
		}
#endif
	}
	else
	{
#endif
#if defined(NETWORK_IPV4_SUPPORTED)
		ip4h = (ip4_header_t *)(buffer + np->net->net_hw_header_size);
		res  = create_ip4_header(np, ip4h, length + net->net_ip4_header_size);

#if defined(NETWORK_SOFTWARE_CHECKSUMS)
		proto_header = buffer + net->net_hw_header_size + net->net_ip4_header_size;
		switch(np->protocol)
		{
			case IP_PROTOCOL_UDP:
				if (0 == (NET_OFFLOAD_CHECKSUM_UDP_IPV4 & net->net_offload_checksum))
				{
					((udp_header_t *)proto_header)->checksum = calculate_udp_checksum_ipv4(ip4h, (udp_header_t *)proto_header);
				}
				break;
#if defined(NETWORK_TCP_SUPPORTED)
			case IP_PROTOCOL_TCP:
				if (0 == (NET_OFFLOAD_CHECKSUM_TCP_IPV4 & net->net_offload_checksum))
				{
					((tcp_segment_header_t *)proto_header)->checksum = calculate_tcp_checksum_ipv4(ip4h, (tcp_segment_header_t *)proto_header);
				}
				break;
#endif
			default:
				break;
		}
#endif
#else
		return -1;
#endif
#if defined(NETWORK_IPV6_SUPPORTED)
	}
#endif
#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		res += create_ethernet_header(net, buffer, np->type, &(np->peer_mac), 0);
	}
#endif
	return res;
}

int add_all_headers_for_udp(uint8_t *buffer, network_packet_info_t *np, uint16_t length)
{
	const network_interface_t *net;
	ip4_header_t *iph;
	udp_header_t *udph;
	int res;

	net = np->net;

	OS_SYS_ASSERT(0 != net); // Sanity check.

	iph = (ip4_header_t *)(buffer + net->net_hw_header_size);

#if defined(NETWORK_IPV6_SUPPORTED)
	if (np->is_ipv6)
	{
		udph = (udp_header_t *)(buffer + net->net_hw_header_size + net->net_ip6_header_size);
		res  = create_udp_header(np, udph, length + net->net_udp_header_size);
		res += create_ip6_header(np, (ip6_header_t *)iph, length + net->net_udp_header_size);
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
		if (0 == (NET_OFFLOAD_CHECKSUM_UDP_IPV6 & net->net_offload_checksum))
		{
			udph->checksum = calculate_udp_checksum_ipv6((ip6_header_t *)iph, udph);
		}
#endif
	}
	else
	{
#endif
#if defined(NETWORK_IPV4_SUPPORTED)
		udph = (udp_header_t *)(buffer + net->net_hw_header_size + net->net_ip4_header_size);
		res  = create_udp_header(np, udph, length + net->net_udp_header_size);
		res += create_ip4_header(np, iph, length + net->net_udp_header_size + net->net_ip4_header_size);
#if defined(NETWORK_SOFTWARE_CHECKSUMS)
		if (0 == (NET_OFFLOAD_CHECKSUM_UDP_IPV4 & net->net_offload_checksum))
		{
			udph->checksum = calculate_udp_checksum_ipv4(iph, udph);
		}
#endif
#else
		return -1;
#endif
#if defined(NETWORK_IPV6_SUPPORTED)
	}
#endif
#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		res += create_ethernet_header(net, buffer, np->type, &(np->peer_mac), 0);
	}
#endif
	// print_all_low_level_headers(net, buffer);
	return res;
}
// ---------------------------------------------------------------------------------------------------------
// Get a managed buffer and set it up so that the data field points to the location where the application is supposed to
// place its data (i.e. leave space for the network headers).
buffer_header_t *get_buffer_for_udp_datagram(network_packet_info_t *np, OS_SYS_Time timeout)
{
	network_interface_t *net;
	buffer_header_t *mb;

	OS_SYS_ASSERT(0 != np);

	net = np->net;

	OS_SYS_ASSERT(0 != net);

	mb = GetPooledBuffer(timeout);

	if (0 == mb)
	{
		return mb;
	}

#if defined(NETWORK_IPV6_SUPPORTED)
	if (np->is_ipv6)
	{
		mb->data = mb->buffer + net->net_hw_header_size + net->net_ip6_header_size + net->net_udp_header_size;
		return mb;
	}
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
	if (!np->is_ipv6)
	{
		mb->data = mb->buffer + net->net_hw_header_size + net->net_ip4_header_size + net->net_udp_header_size;
		return mb;
	}
#endif

	// If we got here, something is seriously wrong.
	// Just release the buffer and return null.
	ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
	return 0;
}

int add_headers_to_udp_datagram(network_packet_info_t *np, buffer_header_t *mb)
{
	int res;

	OS_SYS_ASSERT(0 != np);
	OS_SYS_ASSERT(0 != mb);

	res = add_all_headers_for_udp(mb->buffer, np, (uint16_t)mb->data_length);

	if (0 < res)
	{
		mb->data = mb->buffer;
		mb->data_length += res;
		return mb->data_length;
	}

	return -1;
}

void create_basic_udp_datagram_packet_info(network_packet_info_t *np, network_interface_t *net, int is_ipv6)
{
	OS_SYS_ASSERT(0 != np);
#if !defined(NETWORK_IPV6_SUPPORTED)
	OS_SYS_ASSERT(0 == is_ipv6);
#endif
#if !defined(NETWORK_IPV4_SUPPORTED)
	OS_SYS_ASSERT(0 != is_ipv6);
#endif
	memset(np, 0, sizeof(network_packet_info_t));
	np->is_ipv6 = is_ipv6;
	np->net = net;
#if defined(NETWORK_ETHERNET_SUPPORTED)
	np->our_mac = net->net_my_hw_addr;
#endif
	np->protocol = IP_PROTOCOL_UDP;

#if defined(NETWORK_IPV6_SUPPORTED)
	if (is_ipv6)
	{
		np->our_ip = net->net_my_link_local_ip6_address;
		np->type = ETHERTYPE_IPV6;
	}
#endif
#if defined(NETWORK_IPV4_SUPPORTED)
	if (!is_ipv6)
	{
		SET_IPv4_Addr(np->our_ip, net->net_my_ip_addr);
		np->type = ETHERTYPE_IP;
	}
#endif
}
// ---------------------------------------------------------------------------------------------------------
int NetworkInit(void)
{
#if defined(NETWORK_ETHERNET_SUPPORTED)
	arp_tables_init();
#endif
	LoopBackInterfaceInit();


#if defined(CONFIG_INCLUDE_OUTGOING_PING)
ping_init();
#endif

#if defined(NETWORK_DNS_SUPPORT)
	dns_init();
#endif

#if defined(NETWORK_MDNS_SUPPORT)
	mdns_init();
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
	ipv4_init();
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	ipv6_init();
#endif

#if defined(NETWORK_TCP_SUPPORTED) || defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	tl_xmit_buffer_init();
#endif

#if defined(NETWORK_TCP_SUPPORTED)
	tcp_init();
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udp_init();
#endif

	return 0;
}

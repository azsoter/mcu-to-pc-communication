/*
* icmpv6.c
*
*  Created on: Aug 18, 2023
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
#include <network_config.h>

#if defined(NETWORK_IPV6_SUPPORTED)

#include <network.h>
#include <ethernet.h>
#include <ipv6.h>
#include <icmpv6.h>
#include <ipv6_routing.h>
#include <net_interface.h>
#include <printing.h>

#if defined(NETWORK_DNS_SUPPORT)
#include <dns.h>
#endif

#if defined(CONFIG_INCLUDE_OUTGOING_PING)
#include <ping.h>
#endif

#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
// Calculate the checksum for ICMPv6.
uint16_t calculate_icmpv6_checksum(network_packet_info_t *np, icmpv6_header_t *header, int length)
{
	icmpv6_pseudo_header_t ph;
	uint16_t checksum;

	memset(&ph, 0, sizeof(ph));
	ph.destination_ip = np->peer_ip;
	ph.source_ip = np->our_ip;
	ph.icmpv6_length = htonl(length);
	ph.next_header = IPv6_PROTOCOL_ICMP;
	checksum = in_checksum_acc(0, (uint8_t *)&ph, sizeof(ph));
	checksum = in_checksum_acc(~checksum, (uint8_t *)header, length);
#if defined(NETWORK_VERBOSE_ICMPv6)
	if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
	{
		PRINTF("ICMPv6 checksum = 0x%04x\r\n", checksum);
	}
#endif
	return checksum;
}

void set_icmpv6_checksum(network_packet_info_t *np, icmpv6_header_t *header, int length)
{
	uint16_t checksum;
	header->checksum = 0;
	checksum = calculate_icmpv6_checksum(np, header, length);
	header->checksum = checksum;
}
#endif
// --------------------------------------------------------------------------------------------------------------

// Create a neighbor solicitation message, used for DAD and for 'ARP'-in for MAC addresses.
int create_ipv6_neighbor_solicitation(network_packet_info_t *np, uint8_t *buffer, const ip6_address_t *ip)
{
	const network_interface_t *net = np->net;
	uint8_t *p;
	int i;
	int length;

	icmpv6_neighbor_solicitation_t *icmph = (icmpv6_neighbor_solicitation_t *)(buffer + net->net_hw_header_size + net->net_ip6_header_size);
	memset(icmph, 0, sizeof(icmpv6_neighbor_solicitation_t));
	np->protocol = IPv6_PROTOCOL_ICMP;
	np->type = ETHERTYPE_IPV6;
	np->is_ipv6 = 1;
	icmph->type = ICMPv6_TYPE_NEIGHBOR_SOLICITATION;
	icmph->code = 0;

	length = sizeof(icmpv6_header_t);

	icmph->target_address = *ip;
	length += sizeof(ip6_address_t);
	p = (uint8_t *)(icmph->options);

#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		if (!IP_EQ(ipv6_all_zeroes, np->our_ip))
		{
			((icmpv6_option_link_layer_address_eth_t *)p)->type = ICMPv6_NDP_OPTION_TYPE_SOURCE_LINK_LAYER_ADDRESS;
			((icmpv6_option_link_layer_address_eth_t *)p)->length = 1;

			for (i = 0; i < 6; i++)
			{
				((icmpv6_option_link_layer_address_eth_t *)p)->mac_address[i] = np->net->net_my_hw_addr.bytes[i];
			}

			length += 8;
		}
	}
#endif

	icmph->checksum = 0;
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
	if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV6 & net->net_offload_checksum))
	{
		set_icmpv6_checksum(np, (icmpv6_header_t *)icmph, length);
	}
#endif

	 length += create_ip6_header(np, (ip6_header_t *)(buffer + net->net_hw_header_size), length);
#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		length += create_ethernet_header(np->net, buffer, np->type, &(np->peer_mac), 0);
	}
#endif
	 return length;
}

// Request the HW (MAC) address for an IPv6 address using NDP.
// Used for address resolution (building tables for find the MAC addresses of various nodes).
int send_ipv6_request_for_hw_address(network_interface_t *net, const ip_address_t *sender_ip, const ip6_address_t *ip)
{
	int len, res;
	buffer_header_t *mb;
	network_packet_info_t npi = { 0 };

	npi.net = net;
	npi.type = ETHERTYPE_IPV6;
	npi.is_ipv6 = 1;

#if defined(NETWORK_ETHERNET_SUPPORTED)
	npi.our_mac = net->net_my_hw_addr;
#endif

	npi.our_ip = *sender_ip;
	make_solicited_mode_multicast_address(&(npi.peer_ip), ip);

#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		ipv6_fill_multicast_mac_address(&(npi.peer_ip), npi.peer_mac.bytes);
	}
#endif

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);
	len = create_ipv6_neighbor_solicitation(&npi, mb->buffer, ip);
	mb->data = mb->buffer;
	mb->data_length = len;

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
	{
		PRINTF("%s len = %d\r\n", __FUNCTION__, len);
	}
#endif

	res = NetInterface_Transmit_Buffer(&npi, mb, 8);
	return res;
}

// Duplicate address detection.
int send_ipv6_dad_probe(network_interface_t *net, const ip6_address_t *ip_to_probe_for)
{
	return send_ipv6_request_for_hw_address(net, &ipv6_all_zeroes, ip_to_probe_for);
}

// Create the router solicitation NDP message.
int create_icmpv6_router_solicitation(network_packet_info_t *np, uint8_t *buffer)
{
	const network_interface_t *net = np->net;
	int length;
#if defined(NETWORK_ETHERNET_SUPPORTED)
	icmpv6_option_link_layer_address_eth_t *opt;
	int i;
#endif

	icmpv6_router_solicitation_t *icmph = (icmpv6_router_solicitation_t *)(buffer + net->net_hw_header_size + net->net_ip6_header_size);
	memset(icmph, 0, sizeof(icmpv6_router_solicitation_t));
	np->protocol = IPv6_PROTOCOL_ICMP;
	np->type = ETHERTYPE_IPV6;
	np->is_ipv6 = 1;
	icmph->type = ICMPv6_TYPE_ROUTER_SOLICITATION;
	icmph->code = 0;
	length = sizeof(icmpv6_header_t);

#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		opt = (icmpv6_option_link_layer_address_eth_t *) &(icmph->options);
		opt->type = ICMPv6_NDP_OPTION_TYPE_SOURCE_LINK_LAYER_ADDRESS;
		opt->length = 1;
		for (i = 0; i < 6; i++)
		{
			opt->mac_address[i] = np->our_mac.bytes[i];
		}

		length += 8;
	}
#endif

	icmph->checksum = 0;
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
	if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV6 & net->net_offload_checksum))
	{
		set_icmpv6_checksum(np, (icmpv6_header_t *)icmph, length);
	}
#endif

	length += create_ip6_header(np, (ip6_header_t *)(buffer + net->net_hw_header_size), length);
#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		length += create_ethernet_header(net, buffer, np->type, &(np->peer_mac), 0);
	}
#endif
	return length;
}

// Send out a router solicitation message.
int send_icmpv6_router_solicitation(network_interface_t *net)
{
	int len, res;
	buffer_header_t *mb;
	network_packet_info_t npi = { 0 };

	npi.net = net;
	npi.type = ETHERTYPE_IPV6;
	npi.is_ipv6 = 1;
#if defined(NETWORK_ETHERNET_SUPPORTED)
	npi.our_mac = net->net_my_hw_addr;
#endif
	npi.our_ip = net->net_my_link_local_ip6_address;
	npi.peer_ip = ipv6_all_routers_ll;
#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		// Target is the all routers multicast IPv6 address, this is the matching MAC address.
		ipv6_fill_multicast_mac_address(&ipv6_all_routers_ll, npi.peer_mac.bytes);
	}
#endif
	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);
	len = create_icmpv6_router_solicitation(&npi, mb->buffer);
#if defined(NETWORK_VERBOSE)
	PRINTF("%s len = %d\r\n", __FUNCTION__, len);
#endif
	mb->data = mb->buffer;
	mb->data_length = len;
	res = NetInterface_Transmit_Buffer(&npi, mb, 8);
	return res;
}

// --------------------------------------------------------------------------------------------------------------
// Create an MLD (v1) report, tell other nodes that we are listening on our solicited mode multicast address.
int create_icmpv6_mld_report(network_packet_info_t *np, icmpv6_mld_t *mld)
{
	mld->type = ICMPv6_TYPE_MLD_REPORT;
	mld->code = 0;
	mld->checksum = 0;
	mld->maximum_response_delay = 0;
	mld->reserved =0;
	mld->multicast_address = np->peer_ip;
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
	if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV6 & np->net->net_offload_checksum))
	{
		set_icmpv6_checksum(np, (icmp_header_t *)mld, sizeof(icmpv6_mld_t));
	}
#endif
	return sizeof(icmpv6_mld_t);
}

// Create an MLDv2 report, basically we are telling other nodes that we have switched to 'exclude'
// mode with an empty source list for our solicited mode multicast address.
// Not sure why it is needed but some peaces of network equipment want to see this.
int create_icmpv6_mld_v2_report(network_packet_info_t *np, icmpv6_mld_v2_t *mld)
{
	int length;
	mld->type = ICMPv6_TYPE_MLDv2;
	mld->code = 0;
	mld->checksum = 0;
	mld->reserved =0;
	mld->num_of_records = htons(1);
	mld->records[0].record_type = MLDv2_RECORD_TYPE_CHANGE_TO_EXCLUDE_MODE;
	mld->records[0].aux_data_length = 0;
	mld->records[0].num_of_sources = htons(0);
	make_solicited_mode_multicast_address(&(mld->records[0].multicast_address), &(np->net->net_my_link_local_ip6_address));

	length = sizeof(icmpv6_mld_v2_t) + sizeof(icmpv6_mldv2_multicasst_address_record_t);
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
	if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV6 & np->net->net_offload_checksum))
	{
		set_icmpv6_checksum(np, (icmp_header_t *)mld, length);
	}
#endif
	return length;
}

// Create the IP header with a router alert option, it is needed for sending out MLD (both v1 and v2) messages.
int create_ipv6_header_with_router_alert_for_mld(network_packet_info_t *np, buffer_header_t *mb, int length)
{
	int len;
	network_interface_t *net = np->net;
	ip6_options_header_t *ipv6_options;

	ipv6_options = (ip6_options_header_t *)(mb->buffer + net->net_hw_header_size + net->net_ip6_header_size);
	ipv6_options->next_header = IPv6_PROTOCOL_ICMP;
	ipv6_options->header_extension_length = 0; // This means 8 bytes.

	// Router alert, RFC2711.
	ipv6_options->options_and_padding[0] = 0x05; // Type
	ipv6_options->options_and_padding[1] = 0x02; // Length
	// Value 0 means that the datagram contains a Multicast Listener Discovery message.
	ipv6_options->options_and_padding[2] = 0x00; // Value MSB
	ipv6_options->options_and_padding[3] = 0x00; // Value LSB
	// Padding.
	ipv6_options->options_and_padding[4] = 0x01;
	ipv6_options->options_and_padding[5] = 0x00;

	length += sizeof(ip6_options_header_t);
	np->protocol = IPv6_HEADER_HOP_BY_HOP_OPTIONS;
	len = create_ip6_header_with_parameters(np, (ip6_header_t *)(mb->buffer + net->net_hw_header_size), length, 1);
	return len + sizeof(ip6_options_header_t);
}

// Create and send an MLD report as per previous functions.
// The called chooses v1 or v2.
int send_icmpv6_mld_report(network_interface_t *net, int version)
{
	int len, res;
	buffer_header_t *mb;
	network_packet_info_t npi = { 0 };
	//ip6_options_header_t *ipv6_options;

	npi.net = net;
	npi.type = ETHERTYPE_IPV6;
	npi.is_ipv6 = 1;
#if defined(NETWORK_ETHERNET_SUPPORTED)
	npi.our_mac = net->net_my_hw_addr;
#endif
	npi.our_ip = net->net_my_link_local_ip6_address;

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (1 == version)
	{
#if defined(NETWORK_ETHERNET_SUPPORTED)
		if (NetIF_Ethernet == net->interface_type)
		{
			make_solicited_mode_multicast_address(&(npi.peer_ip), &(npi.our_ip));
			ipv6_fill_multicast_mac_address(&(npi.peer_ip), npi.peer_mac.bytes);
		}
#endif
		len = create_icmpv6_mld_report(&npi, (icmpv6_mld_t *)(mb->buffer + net->net_hw_header_size + net->net_ip6_header_size + sizeof(ip6_options_header_t)));
	}
	else
	{
		npi.peer_ip = ipv6_mld_v2_reports;
#if defined(NETWORK_ETHERNET_SUPPORTED)
		if (NetIF_Ethernet == net->interface_type)
		{
			ipv6_fill_multicast_mac_address(&(npi.peer_ip), npi.peer_mac.bytes);
		}
#endif
		len = create_icmpv6_mld_v2_report(&npi, (icmpv6_mld_v2_t *)(mb->buffer + net->net_hw_header_size + net->net_ip6_header_size + sizeof(ip6_options_header_t)));

	}

	len += create_ipv6_header_with_router_alert_for_mld(&npi, mb, len);

#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		len += create_ethernet_header(net, mb->buffer, npi.type, &(npi.peer_mac), 0);
	}
#endif

	mb->data = mb->buffer;
	mb->data_length = len;

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
	{
		PRINTF("%s(%s,%d) len = %d\r\n", __FUNCTION__, net->net_name, version, len);
		HEXDUMP(mb->data, mb->data_length);
	}
#endif

	res = NetInterface_Transmit_Buffer(&npi, mb, 8);
	return res;
}
// --------------------------------------------------------------------------------------------------------------
// Create an unsolicited neighbor advertisement by filling in the appropriate
// fields in the structure.
//
int create_unsolicited_icmpv6_neighbor_advertisement(network_packet_info_t *np, icmpv6_neighbor_advertisement_t *oh)
{
	network_interface_t *net;
	int i;
	int length;

	if ((0 == np) || (0 == oh))
	{
		return -1;
	}

	net = np->net;

	if (0 == net)
	{
		return -1;
	}

	oh->code = 0;
	oh->type = ICMPv6_TYPE_NEIGHBOR_ADVERTISEMENT;
	oh->flags = htonl(ICMPv6_NEIGHBOR_ADVERTISEMENT_FLAG_OVERRIDE);

	oh->target_address = np->our_ip;
	length = sizeof(icmpv6_header_t) + sizeof(ip6_address_t);

	if (ip6address_equal(&(np->peer_ip), &ipv6_all_zeroes)) // This can happen if someone is bringing up a link local address.
	{
		np->peer_ip = ipv6_all_nodes_ll;
	}

#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		if (ip6address_equal(&(np->peer_ip), &ipv6_all_nodes_ll))
		{
			ipv6_fill_multicast_mac_address(&ipv6_all_nodes_ll, np->peer_mac.bytes);
			np->is_unicast = 0;
		}

		((icmpv6_option_link_layer_address_eth_t *)(oh->options))->type = ICMPv6_NDP_OPTION_TYPE_TARGET_LINK_LAYER_ADDRESS;
		((icmpv6_option_link_layer_address_eth_t *)(oh->options))->length = 1;

		for (i = 0; i < 6; i++)
		{
			((icmpv6_option_link_layer_address_eth_t *)(oh->options))->mac_address[i] = net->net_my_hw_addr.bytes[i];
		}
		length += 8;

		np->our_mac = np->net->net_my_hw_addr;
	}
#endif
	oh->checksum = 0;


#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
	if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV6 & net->net_offload_checksum))
	{
		set_icmpv6_checksum(np, (icmpv6_header_t *)oh, length);
	}
#endif

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
	{
		PUTS("Unsolicited neighbor advertisement:\r\n");
		HEXDUMP(oh, length);
		print_ip6_address(&np->our_ip, "From: ");
		print_ip6_address(&np->peer_ip, "To: ");
		print_ip6_address(&(oh->target_address), "Target ");
	}
#endif
	return length;

}

// Announce our IPv6 address (link-local or SLAAC) by broadcasting it to the link-local all nodes address.
//
int announce_our_ipv6_address(network_interface_t *net, int use_slaac_address)
{
	int len, res;
	buffer_header_t *mb;
	network_packet_info_t npi = { 0 };

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
	{
		PRINTF("%s(%s,%d):\r\n", __FUNCTION__, net->net_name, use_slaac_address);
	}
#endif

	if (0 == net)
	{
		return -1;
	}

	npi.net = net;
	npi.protocol = IPv6_PROTOCOL_ICMP;
	npi.type = ETHERTYPE_IPV6;
	npi.is_ipv6 = 1;
	// npi.is_unicast = 1;

	if (use_slaac_address)
	{
		if (net->net_ipv6_gateway.ipv6_slaac_address_ready)
		{
			npi.our_ip = net->net_ipv6_gateway.my_ipv6_slaac_address;
		}
		else
		{
			return -1;
		}
	}
	else
	{
		npi.our_ip = net->net_my_link_local_ip6_address;
	}

#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		npi.our_mac = net->net_my_hw_addr;
	}
#endif
	npi.peer_ip = ipv6_all_nodes_ll;
	npi.is_unicast = 0;

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return -1;
	}

	len = create_unsolicited_icmpv6_neighbor_advertisement(&npi, (icmpv6_neighbor_advertisement_t *)(mb->buffer + net->net_hw_header_size + net->net_ip6_header_size));

	len += create_ip6_header(&npi, (ip6_header_t *)(mb->buffer + net->net_hw_header_size), len);

#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		len += create_ethernet_header(net, mb->buffer, npi.type, &(npi.peer_mac), 0);
	}
#endif

	mb->data = mb->buffer;
	mb->data_length = len;

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
	{
		//PRINTF("%s(%s,%d) len = %d\r\n", __FUNCTION__, net->net_name, use_slaac_address, len);
		HEXDUMP(mb->data, mb->data_length);
		print_all_low_level_headers(net, mb->data);
	}
#endif

	res = NetInterface_Transmit_Buffer(&npi, mb, 8);
	return res;
}
// --------------------------------------------------------------------------------------------------------------
// Process ICMPv6 messages here.
int process_icmpv6(network_packet_info_t *np, icmpv6_header_t *header, int length, uint8_t hop_limit, uint8_t *output, int output_length)
{
	struct icmp_header *oh;
	int i;
#if defined(NETWORK_ETHERNET_SUPPORTED)
	uint32_t flags; // For neighbor advertisement, etc.
#endif
	uint8_t *p;
	uint16_t checksum;
	uint8_t code = header->code;
	uint8_t type = header->type;
	network_interface_t *net = np->net;

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
	{
		PRINTF("ICMPv6: type = %#04x, code = %#04x, READY = %u\r\n", type, code, np->net->net_is_ipv6_ready);
	}
#endif

#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
	if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV6 & net->net_offload_checksum))
	{
		checksum = calculate_icmpv6_checksum(np, header, length);

#if defined(NETWORK_VERBOSE_CHECKSUM)
		if (0 != (network_verbose & NETWORK_VERBOSE_CHECKSUM))
		{
			PRINTF("Incoming ICMPv6 checksum = %04x\r\n", checksum);
		}
#endif
		if (0 != checksum)
		{
#if defined(NETWORK_VERBOSE_CHECKSUM)
			if (0 != (network_verbose & NETWORK_VERBOSE_CHECKSUM))
			{
				PUTS("ICMPv6 Checksum incorrect.\r\n");
			}
#endif
			return -1;
		}
	}
#endif // defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)


	if (0 == code)
	{
		switch(type)
		{
			case ICMPv6_TYPE_ECHO_REQUEST: // Echo request. Answer it.
#if defined(NETWORK_VERBOSE)
				if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
				{
					PUTS("ICMPv6 Echo request.\r\n");
				}
#endif

				if (length > output_length)
				{
					return -1;
				}

				memcpy(output, header, length);
				oh = (icmpv6_header_t *)output;
				oh->code = 0;
				oh->type = ICMPv6_TYPE_ECHO_REPLY;
				oh->checksum = 0;
				adjust_ipv6_sender_address(np);
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
				if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV6 & net->net_offload_checksum))
				{
					set_icmpv6_checksum(np, oh, length);
				}
#endif
				return length;


			case ICMPv6_TYPE_ECHO_REPLY:
#if defined(CONFIG_INCLUDE_OUTGOING_PING)
				handle_incoming_echo_reply(np, header);
#else
				PRINTF("ICMPv6 Echo Reply id:%u seq no: %u\r\n", ntohs(((icmp_echo_t *)header)->identifier), ntohs(((icmp_echo_t *)header)->sequence_number));
#endif
				return 0;

			case ICMPv6_TYPE_MLD_QUERY:
#if defined(NETWORK_VERBOSE)
				if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
				{
					PRINTF("MLD Query, maximum response delay = %ums\r\n", ntohs(((icmpv6_mld_t *)header)->maximum_response_delay));
				}
#endif
				net->net_ipv6_mld_request = 1;
				return 0;

			case ICMPv6_TYPE_NEIGHBOR_SOLICITATION:

#if defined(NETWORK_VERBOSE)
				if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
				{
					PUTS("ICMPv6 Neighbor Solicitation.\r\n");
					print_ip6_address(&np->peer_ip, "From: ");
					print_ip6_address(&np->our_ip, "To: ");
					print_ip6_address(&(((icmpv6_neighbor_solicitation_t *)header)->target_address), "Looking for ");
					//HEXDUMP(header, length);
				}
#endif
#if !defined(IPV6_LINK_LOCAL_ONLY)
				if ( !(ip6address_equal(&(net->net_my_link_local_ip6_address), &((icmpv6_neighbor_solicitation_t *)header)->target_address)) &&
				      !(net->net_ipv6_gateway.ipv6_slaac_address_ready &&
							ip6address_equal(&net->net_ipv6_gateway.my_ipv6_slaac_address, &((icmpv6_neighbor_solicitation_t *)header)->target_address)))
#else
					if (!(ip6address_equal(&(net->net_my_link_local_ip6_address), &((icmpv6_neighbor_solicitation_t *)header)->target_address)))
#endif
				{
					//	Not looking for our address, ignore it.
#if defined(NETWORK_VERBOSE)
					if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
					{
						print_ip6_address(&((icmpv6_neighbor_solicitation_t *)header)->target_address, "Target Address)");
						print_ip6_address(&(net->net_my_link_local_ip6_address), "Link local address");
#if !defined(IPV6_LINK_LOCAL_ONLY)
						PRINTF("SLAAC Address Ready =%d\r\n", net->net_ipv6_gateway.ipv6_slaac_address_ready);
						if (net->net_ipv6_gateway.ipv6_slaac_address_ready)
						{
							print_ip6_address(&(net->net_ipv6_gateway.my_ipv6_slaac_address), "SLAAC Address");
						}
#endif
						PUTS("Solicitation for the wrong address -- ignoring it.\r\n");
					}
#endif
					return -1;
				}

				oh = (icmpv6_header_t *)output;
				oh->code = 0;
				oh->type = ICMPv6_TYPE_NEIGHBOR_ADVERTISEMENT;
				((icmpv6_neighbor_advertisement_t *)oh)->flags = htonl((ICMPv6_NEIGHBOR_ADVERTISEMENT_FLAG_SOLICITED|ICMPv6_NEIGHBOR_ADVERTISEMENT_FLAG_OVERRIDE));
				((icmpv6_neighbor_advertisement_t *)oh)->target_address = ((icmpv6_neighbor_solicitation_t *)header)->target_address;
				length = sizeof(icmpv6_header_t) + sizeof(ip6_address_t);

				if (ip6address_equal(&(np->peer_ip), &ipv6_all_zeroes)) // This can happen if someone is bringing up a link local address.
				{
					np->peer_ip = ipv6_all_nodes_ll;
#if defined(NETWORK_ETHERNET_SUPPORTED)
					if (NetIF_Ethernet == net->interface_type)
					{
						ipv6_fill_multicast_mac_address(&ipv6_all_nodes_ll, np->peer_mac.bytes);
					}
#endif
				}

				oh->checksum = 0;

#if defined(NETWORK_ETHERNET_SUPPORTED)
				if (NetIF_Ethernet == net->interface_type)
				{
					((icmpv6_option_link_layer_address_eth_t *)((icmpv6_neighbor_advertisement_t *)oh)->options)->type = ICMPv6_NDP_OPTION_TYPE_TARGET_LINK_LAYER_ADDRESS;
					((icmpv6_option_link_layer_address_eth_t *)((icmpv6_neighbor_advertisement_t *)oh)->options)->length = 1;

					for (i = 0; i < 6; i++)
					{
						((icmpv6_option_link_layer_address_eth_t *)((icmpv6_neighbor_advertisement_t *)oh)->options)->mac_address[i] = net->net_my_hw_addr.bytes[i];
					}
					length += 8;
				}
#endif
				oh->checksum = 0;


				//np->our_ip = net->net_my_link_local_ip6_address;
				np->our_ip = ((icmpv6_neighbor_solicitation_t *)header)->target_address;
#if defined(NETWORK_ETHERNET_SUPPORTED)
				np->our_mac = np->net->net_my_hw_addr;
#endif
				np->is_unicast = 1;
#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
				if (0 == (NET_OFFLOAD_CHECKSUM_ICMPV6 & net->net_offload_checksum))
				{
					set_icmpv6_checksum(np, oh, length);
				}
#endif
#if defined(NETWORK_VERBOSE)
				if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
				{
					PUTS("Sending advertisement as a response:\r\n");
					HEXDUMP(oh, length);
					print_ip6_address(&np->our_ip, "From: ");
					print_ip6_address(&np->peer_ip, "To: ");
					print_ip6_address(&(((icmpv6_neighbor_advertisement_t *)oh)->target_address), "Target ");
				}
#endif
				return length;


			case ICMPv6_TYPE_NEIGHBOR_ADVERTISEMENT:
#if defined(NETWORK_VERBOSE)
				if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
				{
					PUTS("ICMPv6 Neighbor Advertisement.\r\n");
					HEXDUMP(header, length);
				}
#endif

				if (ip6address_equal(&(net->net_my_link_local_ip6_address), &((icmpv6_neighbor_advertisement_t *)header)->target_address))
				{
					// Since we can send advertisement, if we receive one, we need to check if we have sent it ourselves.
					// Normally this should not happen since we don't receive our own broadcasts,
					// but the MAC can be programmed to accept them.
					if (np->is_looped)
					{
#if defined(NETWORK_VERBOSE_ICMPv6)
						if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
						{
							PUTS("We have sent this advertisement, just ignore it.\r\n");
						}
#endif
						return 0;
					}

#if defined(NETWORK_VERBOSE_ICMPv6)
					if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
					{
						PUTS("Duplicate address (Link Local).\r\n");
						HEXDUMP(header + 1, sizeof(ip6_address_t));
					}
#endif
					net->net_ipv6_link_local_address_is_duplicate = 1;
					return 0;
				}
#if !defined(IPV6_LINK_LOCAL_ONLY)
				else if (net->net_ipv6_gateway.ipv6_slaac_address_is_set &&
						ip6address_equal(&net->net_ipv6_gateway.my_ipv6_slaac_address, &((icmpv6_neighbor_advertisement_t *)header)->target_address))
				{
					// Same as above.
					if (np->is_looped)
					{
#if defined(NETWORK_VERBOSE_ICMPv6)
						if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
						{
							PUTS("We have sent this advertisement, just ignore it.\r\n");
						}
#endif
						return 0;
					}

#if defined(NETWORK_VERBOSE_ICMPv6)
					if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
					{
						PUTS("Duplicate address (SLAAC).\r\n");
						HEXDUMP(header + 1, sizeof(ip6_address_t));
					}
#endif
					net->net_ipv6_gateway.ipv6_slaac_address_is_duplicate = 1;
					return 0;
				}
#endif
				else
				{
#if defined(NETWORK_ETHERNET_SUPPORTED)
					if (net->net_is_ipv6_ready) // Interface is up, we must have asked for someone's hardware address.
					{
						flags = ntohl((((icmpv6_neighbor_advertisement_t *)header)->flags));
#if defined(NETWORK_VERBOSE)
						if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
						{
							PRINTF("Flags = 0x%08x\r\n", flags);
							PUTS("Adding neighbor cache entry....\r\n");
						}
#endif
						if (0 != (flags & (ICMPv6_NEIGHBOR_ADVERTISEMENT_FLAG_SOLICITED | ICMPv6_NEIGHBOR_ADVERTISEMENT_FLAG_OVERRIDE)))
						{
							//add_arp_table_entry(np->peer_ip, &(np->peer_mac));
							ipv6_add_or_update_neighbor_information(&(np->peer_ip), &(np->peer_mac),
									0 != (flags & ICMPv6_NEIGHBOR_ADVERTISEMENT_FLAG_ROUTER),
									0 == (flags & ICMPv6_NEIGHBOR_ADVERTISEMENT_FLAG_SOLICITED));
						}
						return 0;
					}
#endif
				}
				return 0;
#if !defined(IPV6_LINK_LOCAL_ONLY)
			case ICMPv6_TYPE_ROUTER_ADVERTISEMENT:
#if defined(NETWORK_VERBOSE)
				if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
				{
					PUTS("\r\n-------- ICMPv6 NDP Router Advertisement. -------\r\n");
					PRINTF("IPv6 header hop_limit = %d.\r\n", hop_limit);
					print_ip_address(np->peer_ip, "From:");
					print_ip_address(np->our_ip, "To:  ");
					PRINTF("Autoconfig Flags=0x%08x\r\n",ntohl(((icmpv6_router_advertisement_t *)header)->autoconfig_flags));
					PRINTF("Router lifetime=%d\r\n",ntohs(((icmpv6_router_advertisement_t *)header)->router_lifetime));
				}
#endif
				if (255 != hop_limit)
				{
					// Sanity check, hop_limit must be 255, i.e. the packet did not come from outseide the local network.
					return 0;
				}

				if (0 == ntohs(((icmpv6_router_advertisement_t *)header)->router_lifetime))
				{
					// Not a default router.
					return 0;
				}


				if (!net->net_ipv6_gateway.is_valid)
				{
					// Gateway router information is not valid, start fresh.
					ipv6_router_reset(&(net->net_ipv6_gateway));
					lock_ipv6_router_config();
						net->net_ipv6_gateway.router_ip_address = np->peer_ip;
					unlock_ipv6_router_config();
				}
				else
				{
					if (!IP_EQ(net->net_ipv6_gateway.router_ip_address, np->peer_ip))
					{
						// Advertisement for some other router than what we use as our default gateway.
						// Just ignore it for now.
						return 0;
					}
				}

				lock_ipv6_router_config();
					net->net_ipv6_gateway.router_lifetime = ntohs(((icmpv6_router_advertisement_t *)header)->router_lifetime);
					// net->net_ipv6_gateway.router_lifetime = 120; // 2 minutes, For EXPERIMENTATION ONLY!
					net->net_ipv6_gateway.cur_hop_limit = ((icmpv6_router_advertisement_t *)header)->cur_hop_limit;
					net->net_ipv6_gateway.timestamp = OS_SYS_GET_TIME_TICKS();
					net->net_ipv6_gateway.state_changed = 1;
					net->net_ipv6_gateway.is_valid = 1;

					p = (uint8_t *)((icmpv6_router_advertisement_t *)header)->options;
					while (p < (((uint8_t *)header) + length))
					{
						if (0 == ((icmpv6_option_t *)p)->length)
						{
							break;
						}

						if (ICMPv6_NDP_OPTION_TYPE_PREFIX_INFORMATION == ((icmpv6_option_t *)p)->type)
						{
#if defined(NETWORK_VERBOSE)
							if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
							{
								print_ipv6_prefix((&((icmpv6_option_prefix_information_t *)p)->prefix), ((icmpv6_option_prefix_information_t *)p)->prefix_length, "Prefix");
								PRINTF("Flags =0x%02x\r\n", ((icmpv6_option_prefix_information_t *)p)->flags);
							}
#endif
							net->net_ipv6_gateway.prefix = ((icmpv6_option_prefix_information_t *)p)->prefix;
							net->net_ipv6_gateway.prefix_length = ((icmpv6_option_prefix_information_t *)p)->prefix_length;
							net->net_ipv6_gateway.prefix_on_link = (0 != (((icmpv6_option_prefix_information_t *)p)->flags & ICMPv6_OPTION_PREFIX_INFORMATION_ON_LINK_FLAG));
							if (0 != (ICMPv6_OPTION_PREFIX_INFORMATION_AUTONOMOUS_ADDRESS_CONFIGURATION_FLAG &
									((icmpv6_option_prefix_information_t *)p)->flags) )
							{
								if (!net->net_ipv6_gateway.ipv6_slaac_address_is_set)
								{
									if (64 == net->net_ipv6_gateway.prefix_length)
									{
										memcpy(net->net_ipv6_gateway.my_ipv6_slaac_address.bytes, net->net_ipv6_gateway.prefix.bytes, 8);
										memcpy(net->net_ipv6_gateway.my_ipv6_slaac_address.bytes + 8, net->net_my_link_local_ip6_address.bytes + 8, 8);
										net->net_ipv6_gateway.ipv6_slaac_address_is_set = 1;
										//net->net_ipv6_retransmit_count = IPV6_MAX_MULTICAST_SOLICIT;
#if defined(NETWORK_VERBOSE)
										if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
										{
											print_ip6_address(&(net->net_ipv6_gateway.my_ipv6_slaac_address), "SLAAC");
										}
#endif
									}
								}
							}
						}
#if 0 /* Currently can't test it, since none of the routers I have access to seem to send this parameter. */
						else if ((ICMPv6_NDP_OPTION_TYPE_MTU == ((icmpv6_option_t *)p)->type) && (1 == ((icmpv6_option_t *)p)->length))
						{
							net->net_ipv6_gateway.mtu = ntohl(((icmpv6_option_mtu_t *)p)->mtu);
#if defined(NETWORK_VERBOSE)
							if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
							{
								PRINTF("ICMPv6 Router Advertisement MTU Option = %u\r\n", net->net_ipv6_gateway.mtu);
							}
#endif
						}
#endif
#if defined(NETWORK_DNS_SUPPORT)
						else if (ICMPv6_NDP_OPTION_TYPE_RDNSS == ((icmpv6_option_t *)p)->type)
						{
#if defined(NETWORK_VERBOSE)
							if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
							{
								PRINTF("Option RDNSS: length = %d\r\n", ((icmpv6_option_t *)p)->length);
								// HEXDUMP(p, 8 * ((icmpv6_option_t *)p)->length);
							}
#endif
							for (i = 1; ((icmpv6_option_t *)p)->length >= ((2*i) + 1); i++)
							{
#if defined(NETWORK_VERBOSE)
								if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
								{
									print_ip6_address(&(((icmpv6_option_rdnss_t *)p)->rdnss[i - 1]), "RDNS Server");
								}
#endif
								record_dns_server(&(((icmpv6_option_rdnss_t *)p)->rdnss[i - 1]), ntohl(((icmpv6_option_rdnss_t *)p)->lifetime), net);
							}
						}
#endif
						p += 8 * ((icmpv6_option_t *)p)->length;
					}
				unlock_ipv6_router_config();
#if defined(NETWORK_ETHERNET_SUPPORTED)
				if (net->net_is_ipv6_ready)
				{
					//send_ipv6_request_for_hw_address(net, &(net->net_my_link_local_ip6_address), &(np->peer_ip));
					conditionally_send_ipv6_request_hw_address(net, &(np->peer_ip), &(np->peer_mac));
				}
#endif
				return 0;
#endif // !defined(IPV6_LINK_LOCAL_ONLY)

			default:
				return 0;
	  }
	}
	return 0;
}

#endif /* NETWORK_IPV6_SUPPORTED */

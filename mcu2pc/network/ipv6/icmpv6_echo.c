/*
* ipv6_echo.c
*
*  Created on: Aug 13, 2023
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
#include <stdint.h>
#include <network_config.h>

#if defined(NETWORK_IPV6_SUPPORTED)
#include <network.h>
#include <ethernet.h>
#include <ipv6.h>
#include <icmpv6.h>
#include <ipv6_routing.h>
#include <net_interface.h>
#include <managed_buffers.h>
#include <printing.h>


static uint16_t echo_request_id = 0;
static uint16_t echo_request_seq_no = 0;

int icmpv6_send_echo_request(network_interface_t *net, const ip_address_t *peer)
{
	int length, res;
	buffer_header_t *mb;
	icmp_echo_t *echo;
	network_packet_info_t npi = { 0 };

	npi.net = net;
	npi.type = ETHERTYPE_IPV6;
	npi.protocol = IPv6_PROTOCOL_ICMP;
#if defined(NETWORK_ETHERNET_SUPPORTED)
	npi.our_mac = net->net_my_hw_addr;
#endif
	npi.our_ip = *ipv6_choose_our_address(net, peer);
	npi.peer_ip = *peer;
	npi.is_ipv6 = 1;
#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		res = fill_in_destination_hardware_address_ipv6(&npi, 10000);

		if (0 > res)
		{
			return -1;
		}
	}
#endif
	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);
	echo = (icmp_echo_t *)(mb->buffer + net->net_hw_header_size + net->net_ip6_header_size);
	echo->type = ICMPv6_TYPE_ECHO_REQUEST;
	echo->code = 0;
	echo_request_id += 1;
	echo->identifier = htons(echo_request_id);
	echo_request_seq_no += 1;
	echo->sequence_number = htons(echo_request_seq_no);
	length = sizeof(icmp_echo_t);
	// length += create_ip6_header(&npi, (ip6_header_t *)(mb->buffer + net->net_hw_header_size), length);
	length += create_ip6_header_with_parameters(&npi, (ip6_header_t *)(mb->buffer + net->net_hw_header_size), length, 64);
#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		length += create_ethernet_header(net, mb->buffer, npi.type , &(npi.peer_mac), 0);
	}
#endif
	mb->data = mb->buffer;
	mb->data_length = length;

	// print_ip6_address(peer, "Pinging");

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_ICMPv6))
	{
		PRINTF("%s length = %d\r\n", __FUNCTION__, length);
		HEXDUMP(mb->data, mb->data_length);
	}
#endif
	res = NetInterface_Transmit_Buffer(&npi, mb, 8);
	return res;
}

#endif

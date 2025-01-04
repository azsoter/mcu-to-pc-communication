/*
* datagram_proto_interface.c
*
*  Created on: Dec. 16, 2022
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2022-2025.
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

#include <datagram_proto.h>

#if defined(CONFIG_USE_DATAGRAM_BASED_TRANSPORT)

#include <network.h>
#include <ethernet.h>
#include <printing.h>
#include <stdbool.h>
#include <string.h>
#include <managed_buffers.h>
#include <packetized.h>
#include <packetized_datagram.h>
#include <hires_time.h>
#include <arp_tables.h>
#include <net_interface.h>

#if defined(NETWORK_IPV6_SUPPORTED)
#include <ipv6.h>
#include <ipv6_routing.h>
#endif

#include <datagram_proto_interface.h>
#include <datagram_proto_handler.h>

uint32_t DatagramTimeStampTime(void)
{
	return OS_SYS_GET_TIME_TICKS(); // This is supposed to be in milliseconds.
}

int TransmitDatagram(DatagramHandler_t *dgh, uint8_t *buffer, uint16_t length)
{
	int res;
	OS_SYS_ASSERT(0 != dgh);
	NetStats.datagram_tx++;

	res = NetInterface_Transmit_DataPacket(&(dgh->ConnectionDetails), buffer, length, NETWORK_USE_DEFAULT_TIMEOUT);

	if (0 > res)
	{
		PRINTF("%s() res = %d\r\n", __FUNCTION__, res);
		return (ETHERNET_RESULT_NO_BUFFER == res) ? DATAGRAM_ERROR_TX_ERROR_NO_BUFFER : DATAGRAM_ERROR_TX_FAILED;
	}
	return res;
}

int TransmitDatagramMB(DatagramHandler_t *dgh, buffer_header_t *mb)
{
	int res;
	OS_SYS_ASSERT(0 != dgh);
	NetStats.datagram_tx++;

	res = NetInterface_Transmit_Buffer(&(dgh->ConnectionDetails), mb, NETWORK_USE_DEFAULT_TIMEOUT);

	if (0 > res)
	{
		PRINTF("%s() res = %d\r\n", __FUNCTION__, res);
		return (ETHERNET_RESULT_NO_BUFFER == res) ? DATAGRAM_ERROR_TX_ERROR_NO_BUFFER : DATAGRAM_ERROR_TX_FAILED;
	}
	return res;
}

int AddLowerLevelHeadersToDatagram(DatagramHandler_t *dgh, uint8_t *buffer, uint16_t length)
{
	return add_all_headers_for_udp(buffer, &(dgh->ConnectionDetails), length);
}

void SetDatagramPayloadOffset(DatagramHandler_t *dgh, network_packet_info_t *np)
{
	#if defined(NETWORK_IPV6_SUPPORTED)
		if (np->is_ipv6)
		{
			dgh->ConnectionDetails.payload_offset = np->net->net_hw_header_size + np->net->net_ip6_header_size + np->net->net_udp_header_size;
		}
	else
		{
	#endif
			dgh->ConnectionDetails.payload_offset = np->net->net_hw_header_size + np->net->net_ip4_header_size + np->net->net_udp_header_size;
	#if defined(NETWORK_IPV6_SUPPORTED)
		}
	#endif
}

int FillConnectionDetailsForDatagramProtocol(network_packet_info_t *details, network_interface_t *net, ip_address_t peer_ip, int use_ipv6)
{
	int res;
	network_packet_info_t np = { 0 };

	OS_SYS_ASSERT(0 != details);
	OS_SYS_ASSERT(0 != net);

	np.net = net;
	np.is_ipv6 = use_ipv6;
	np.peer_ip = peer_ip;
#if defined(NETWORK_ETHERNET_SUPPORTED)
	np.our_mac = net->net_my_hw_addr;
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	if (np.is_ipv6)
	{
		np.type = ETHERTYPE_IPV6;
		np.payload_offset = net->net_hw_header_size + net->net_ip6_header_size + net->net_udp_header_size;
		// np.our_ip = net->net_my_link_local_ip6_address; /** TODO Need something more sophisticated for full IPv6 support. **/
		np.our_ip = *ipv6_choose_our_address(net, &peer_ip);
	}
	else
	{
#endif
#if defined(NETWORK_IPV4_SUPPORTED)
		np.type = ETHERTYPE_IP;
		np.payload_offset = net->net_hw_header_size + net->net_ip4_header_size + net->net_udp_header_size;
		SET_IPv4_Addr(np.our_ip, net->net_my_ip_addr);
#endif
#if defined(NETWORK_IPV6_SUPPORTED)
	}
#endif

	np.our_port = datagram_handler_port;
	np.peer_port = datagram_handler_port;
	np.protocol = IP_PROTOCOL_UDP;

#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		res = fill_in_destination_hardware_address(&np, 10000);

		if (0 != res)
		{
			return res;
		}
	}
#endif

	*details = np;
	(void)res; // To pacify the compiler.
	return 0;
}

uint32_t DatagramGetUnacknowledgedWindowSize(network_interface_t *net)
{
	uint32_t ws = NetInterface_LowLevelPacketBufferCount(net);
	return (0 == ws) ? 1 : ws;
}
#endif // CONFIG_USE_DATAGRAM_BASED_TRANSPORT

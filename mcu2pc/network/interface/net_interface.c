/*
* net_interface.c
*
*  Created on: Oct 19, 2023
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


#include <net_interface.h>
#include <ethernet.h>
#include <ppp.h>
#include <printing.h>

// The index of the network interface's slot inside the NetworkInterfaces[] array.
// In some cases it is easier to keep tract of a collection of interfaces as numbers rather than a series of pointers.
int NetInterface_IndexOf(const network_interface_t *net)
{
	int i;

	for (i = 0; 0 != NetworkInterfaces[i]; i++)
	{
		if (net == NetworkInterfaces[i])
		{
			return i;
		}
	}

	return -1;
}

#if defined(NETWORK_IPV4_SUPPORTED)
int NetInterface_IsIpv4Up(network_interface_t *net)
{
	if (0 == net)
	{
		return 0;
	}

	return net->net_is_ready;
}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
int NetInterface_HasIpv6LocalAddress(network_interface_t *net)
{
	if (0 == net)
	{
		return 0;
	}

	return net->net_is_ipv6_ready;
}

int NetInterface_HasIpv6Router(network_interface_t *net)
{
	if (0 == net)
	{
		return 0;
	}

	return net->net_ipv6_gateway.is_valid;
}

int NetInterface_HasIpv6SlaacAddress(network_interface_t *net)
{
	if (0 == net)
	{
		return 0;
	}

	return net->net_ipv6_gateway.ipv6_slaac_address_ready;
}
#endif

int NetInterface_IsUp(network_interface_t *net)
{
	int f = 0;

#if defined(NETWORK_IPV4_SUPPORTED)
	f = NetInterface_IsIpv4Up(net);
#endif

	if (f)
	{
		return f;
	}

#if defined(NETWORK_IPV6_SUPPORTED)
	f = NetInterface_HasIpv6LocalAddress(net);
#endif

	return f;
}

int NetInterface_Transmit_DataPacket(const network_packet_info_t *np, uint8_t *data, uint16_t length, unsigned int retries)
{
	const network_interface_t *net;
	uint16_t protocol;

	OS_SYS_ASSERT(0 != np); // Sanity check.

	net = np->net;

	OS_SYS_ASSERT(0 != net); // Sanity check.

	switch(net->interface_type)
	{
#if defined(NETWORK_ETHERNET_SUPPORTED)
		case NetIF_Ethernet:
			return ethernet_transmit_data_packet_with_retries(net, data, length, retries);
#endif

#if defined(NETWORK_PPP_SUPPORTED)
		case NetIF_PPP:
			protocol = np->is_ipv6 ? PPP_PROTOCOL_IPV6 : PPP_PROTOCOL_IP;
			return ppp_output_internet_packet((ppp_state_t *)(net->device), protocol, data, length);
#endif

		case NetIF_Local:
			return  LoopbackTransmitData(data, length, np->is_ipv6, retries);

		default:
			PRINTF("Unknown network interface type %u\r\n", net->interface_type);
			break;
	}
	(void)protocol; // To pacify the compiler.
	return -1;
}

int NetInterface_Transmit_Buffer(const network_packet_info_t *np, buffer_header_t *mb, unsigned int retries)
{
	const network_interface_t *net;
	int res;

	OS_SYS_ASSERT(0 != np); // Sanity check.

	net = np->net;

	OS_SYS_ASSERT(0 != net); // Sanity check.

	switch(net->interface_type)
	{
#if defined(NETWORK_ETHERNET_SUPPORTED)
		case NetIF_Ethernet:
			return ethernet_transmit_buffer_with_retries(net, mb, retries);
#endif
		case NetIF_Local:
			return LoopbackTransmitBuffer(mb, np->is_ipv6, retries);

		default:
			res = NetInterface_Transmit_DataPacket(np, mb->data, mb->data_length, retries);
			ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
			return res;
	}

	return -1;
}

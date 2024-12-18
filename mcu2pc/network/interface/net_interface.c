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
// Is the interface ready for IPv4 networking?
//
int NetInterface_IsIpv4Up(const network_interface_t *net)
{
	if (0 == net)
	{
		return 0;
	}

	return net->net_is_ready;
}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
// Does the interface have a valid IPv6 link-local address?
//
int NetInterface_HasIpv6LocalAddress(const network_interface_t *net)
{
	if (0 == net)
	{
		return 0;
	}

	return net->net_is_ipv6_ready;
}

// Does the interface have a valid IPv6 router/gateway?
//
int NetInterface_HasIpv6Router(const network_interface_t *net)
{
	if (0 == net)
	{
		return 0;
	}

	return net->net_ipv6_gateway.is_valid;
}

// Does the interface have a valid address from SLAAC?
//
int NetInterface_HasIpv6SlaacAddress(const network_interface_t *net)
{
	if (0 == net)
	{
		return 0;
	}

	return net->net_ipv6_gateway.ipv6_slaac_address_ready;
}
#endif

// Is the interface usable (can it do IP networking)?
//
int NetInterface_IsUp(const network_interface_t *net)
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

// All IP addresses are either valid or have already failed to acquire them and we are no longer negotiating.
//
int NetInterface_NegotiationFinished(const network_interface_t *net)
{
	int v4_done = 1;
	int v6_ll_done = 1;
	int v6_slaac_done = 1;

#if defined(NETWORK_IPV4_SUPPORTED)
	v4_done = net->net_is_ready;
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	 // IPv6 link-local address has been negotiated (and valid) or failed as duplicate (we have stopped negotiating).
	v6_ll_done = net->net_is_ipv6_ready || net->net_ipv6_link_local_address_is_duplicate;
#if !defined(IPV6_LINK_LOCAL_ONLY)
	if (net->net_ipv6_gateway.is_valid)
	{
		// If we have a valid IPv6 router check SLAAC state.
		// IPv6 address from SLAAC has been negotiated (and valid) or failed as duplicate (we have stopped negotiating).
		v6_slaac_done = net->net_ipv6_gateway.ipv6_slaac_address_ready || net->net_ipv6_gateway.ipv6_slaac_address_is_duplicate;
	}
	else
	{
		// If we don't have a valid router, check if we ran out of solicitation retries already.
		// If we did, and still did not get a router from a router advertisement
		// we no longer expect to find a router and get an address from SLAAC.
		v6_slaac_done = (IPV6_MAX_MULTICAST_SOLICIT <= net->net_ipv6_gateway.solicitations_sent_since_last_advertisement);
	}
#endif
#endif
	return v4_done && v6_ll_done && v6_slaac_done;
}

// A higher level interface to creating Ethernet headers, etc.
// It returns the size of the header created.
//
int NetInterface_AddHardwareHeaders(const network_packet_info_t *np, uint8_t *buffer, const int is_broadcast)
{
#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == np->net->interface_type)
	{
		return create_ethernet_header(np->net, buffer, np->type , &(np->peer_mac), is_broadcast);
	}
#endif
	return 0;
}

// Transmit a data packet over the interface.
//
int NetInterface_Transmit_DataPacket(const network_packet_info_t *np, uint8_t *data, uint16_t length, uint32_t timeout_ms)
{
	const network_interface_t *net;
	uint16_t protocol;

	OS_SYS_ASSERT(0 != np); // Sanity check.

	net = np->net;

	OS_SYS_ASSERT(0 != net); // Sanity check.

	timeout_ms = (NETWORK_USE_DEFAULT_TIMEOUT == timeout_ms) ? ETHERNET_BUFFER_FULL_TIMEOUT_MS : timeout_ms;

	switch(net->interface_type)
	{
#if defined(NETWORK_ETHERNET_SUPPORTED)
		case NetIF_Ethernet:
			return Ethernet_Transmit_DataPacket(net, data, length, timeout_ms);
#endif

#if defined(NETWORK_PPP_SUPPORTED)
		case NetIF_PPP:
			protocol = np->is_ipv6 ? PPP_PROTOCOL_IPV6 : PPP_PROTOCOL_IP;
			return ppp_output_internet_packet((ppp_state_t *)(net->device), protocol, data, length);
#endif

		case NetIF_Local:
			return  LoopbackTransmitData(data, length, np->is_ipv6, timeout_ms);

		default:
			PRINTF("Unknown network interface type %u\r\n", net->interface_type);
			break;
	}
	(void)protocol; // To pacify the compiler.
	return -1;
}

// Transmit a data packet in a managed buffer over the interface.
// The buffer may be handed over entirely to the lower-level transmitter code.
//
int NetInterface_Transmit_Buffer(const network_packet_info_t *np, buffer_header_t *mb, uint32_t timeout_ms)
{
	const network_interface_t *net;
	int res;

	OS_SYS_ASSERT(0 != np); // Sanity check.

	net = np->net;

	OS_SYS_ASSERT(0 != net); // Sanity check.

	timeout_ms = (NETWORK_USE_DEFAULT_TIMEOUT == timeout_ms) ? ETHERNET_BUFFER_FULL_TIMEOUT_MS : timeout_ms;

	switch(net->interface_type)
	{
#if defined(NETWORK_ETHERNET_SUPPORTED)
		case NetIF_Ethernet:
			return Ethernet_Transmit_Buffer(net, mb, timeout_ms);
#endif
		case NetIF_Local:
			return LoopbackTransmitBuffer(mb, np->is_ipv6, timeout_ms);

		default:
			res = NetInterface_Transmit_DataPacket(np, mb->data, mb->data_length, timeout_ms);
			ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
			return res;
	}

	return -1;
}

uint32_t NetInterface_LowLevelPacketBufferCount(const network_interface_t *net)
{
	if (0 != net)
	{
		switch(net->interface_type)
		{
#if defined(NETWORK_ETHERNET_SUPPORTED)
			case NetIF_Ethernet:
				return ethernet_rx_buffer_count(net);
#endif
			case NetIF_Local:
				return NETWORK_NUMBER_OF_LOOPBACK_BUFFERS;

			default:
				return 1;
		}
	}
	return 0;
}

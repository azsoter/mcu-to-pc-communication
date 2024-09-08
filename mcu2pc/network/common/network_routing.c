/*
* network_routing.c
*
*  Created on: Nov 5, 2023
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


// This is really just a skeleton concept of 'routing' something to an interface.
// A proper one will probably require a ton of work.

#include <network_routing.h>
#include <net_interface.h>
#include <network_interfaces.h>
#include <network.h>
#include <arp_tables.h>

#if defined(NETWORK_IPV6_SUPPORTED)
#include <ipv6_routing.h>
#endif

static int is_interface_up(network_interface_t *net, int is_ipv6)
{
#if defined(NETWORK_IPV4_SUPPORTED)
	if (!is_ipv6)
	{
		if (NetInterface_IsIpv4Up(net))
		{
			return 1;
		}
	}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	if (is_ipv6)
	{
		if (NetInterface_HasIpv6LocalAddress(net) || NetInterface_HasIpv6SlaacAddress(net))
		{
			return 1;
		}
	}
#endif
	return 0;
}


static int is_interface_ok(network_interface_t *net, const ip_address_t *my_address, const ip_address_t *remote_address, int is_ipv6)
{
#if defined(NETWORK_IPV4_SUPPORTED)
	ip_address_t tmp_addr;
#endif

	if (IP_EQ(IP_ADDRESS_ZERO, *my_address))
	{
		return is_interface_up(net, is_ipv6);
	}

#if defined(NETWORK_IPV6_SUPPORTED)
	if (is_ipv6)
	{
		if (NetInterface_HasIpv6LocalAddress(net))
		{
			if (IP_EQ(net->net_my_link_local_ip6_address, *my_address))
			{
				return 1;
			}
		}

		if (NetInterface_HasIpv6SlaacAddress(net))
		{
			if (IP_EQ(net->net_ipv6_gateway.my_ipv6_slaac_address, *my_address))
			{
				return 1;
			}
		}
	}
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
	if (!is_ipv6)
	{
		if (NetInterface_IsIpv4Up(net))
		{
			SET_IPv4_Addr(tmp_addr, net->net_my_ip_addr);
			if (IP_EQ(tmp_addr, *my_address))
			{
				return 1;
			}
		}
	}
#endif

	return 0;
}

// We should do all sorts of things in here to figure out which interface can reach the remote address from our IP address.
// For now just try to pick a reasonable default interface, but it may need more code later.
network_interface_t *network_get_suitable_interface(const ip_address_t *my_address, const ip_address_t *remote_address, int is_ipv6)
{
	network_interface_t *net;
	network_interface_t **nets;

	if (is_loopback_address(remote_address))
	{
		return &LoopBackInterface;
	}

	// Try to find a good match.
	for(nets = NetworkInterfaces; 0 != *nets; nets++)
	{
		net = *nets;
		if (&LoopBackInterface != net)
		{
			if (is_interface_ok(net, my_address, remote_address, is_ipv6))
			{
				return net;
			}
		}
	}

	// Or any real interface that is at least up......
	for(nets = NetworkInterfaces; 0 != *nets; nets++)
	{
		net = *nets;
		if (&LoopBackInterface != net)
		{
			if (is_interface_up(net, is_ipv6))
			{
				return net;
			}
		}
	}

	// This is probably useless, but it seems the loop-back interface is the only choice at the moment......
	return &LoopBackInterface;
}

// Fill in details of a network packet info structure so it is suitable for generating packets.
// The peer's IP address and the flag if it is an IPv6 address has to be already populated when this function is called.
// The function will then find a network interface that will likely work for communicating with the peer.
// If our IP is not populated it will be set based on the network interface chosen.
// Some other filed, such as ethertype and the size of the headers (up to the IP header) will also be filled in.
//
// 2024-09-07:
// These operations have already been implemented in the TCP and UDP socket interface some time ago.
// This is an attempt to factor out the functionality and create a a more generic function,
// suitable to support code that does not even use the socket interface.
//
int populate_network_info_details(network_packet_info_t *np, uint32_t timeout_ms)
{
	network_interface_t *net;
	int res;

	OS_SYS_ASSERT(0 != np);

	if (IP_EQ(IP_ADDRESS_ZERO, np->peer_ip))
	{
		return -1;
	}

	if (0 == np->net)
	{
		net = network_get_suitable_interface(&(np->our_ip), &(np->peer_ip), np->is_ipv6);
		if (0 == net)
		{
			return -1;
		}
		np->net = net;
	}
	else
	{
		net = np->net;
	}

	if (IP_EQ(IP_ADDRESS_ZERO, np->our_ip))
	{
		if (np->is_ipv6)
		{
#if defined(NETWORK_IPV6_SUPPORTED)
			np->our_ip = *ipv6_choose_our_address(net, &(np->peer_ip));
			np->type = ETHERTYPE_IPV6;
			np->payload_offset = net->net_hw_header_size + net->net_ip6_header_size;
#else
			return -1;
#endif
		}
		else
		{
#if defined(NETWORK_IPV4_SUPPORTED)
			SET_IPv4_Addr(np->our_ip, net->net_my_ip_addr);
			np->type = ETHERTYPE_IP;
			np->payload_offset = net->net_hw_header_size + net->net_ip4_header_size;
#else
			return -1;
#endif
		}
	}

#if defined(NETWORK_ETHERNET_SUPPORTED)
	np->our_mac = net->net_my_hw_addr;

	if (NetIF_Ethernet == net->interface_type)
	{
		res = fill_in_destination_hardware_address(np, timeout_ms);
		if (0 > res)
		{
			return -1;
		}
	}
#endif

	return 0;
}

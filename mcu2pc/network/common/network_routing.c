/*
* network_routing.c
*
*  Created on: Nov 5, 2023
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2023.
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

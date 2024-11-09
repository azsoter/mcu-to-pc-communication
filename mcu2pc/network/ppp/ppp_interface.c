/*
* ppp_interface.c
*
*  Created on: Oct 18, 2023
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

#include <ppp.h>
#include <ppp_interface.h>

#if defined(NETWORK_PPP_SUPPORTED)

#include <string.h>

#if defined(NETWORK_DNS_SUPPORT)
#include <dns_internal.h>
#endif

 void PPPInterfaceInit(network_interface_t *net)
{
 	memset(net, 0, sizeof(network_interface_t));

 	net->net_name[0] = 'p';
 	net->net_name[1] = 'p';
 	net->net_name[2] = 'p';
 	net->net_name[3] = '0';
 	net->net_name[4] = '\0';

 	net->net_mtu = NETWORK_DEFAULT_MTU;

 	net->net_hw_header_size = 0;
	net->net_ip4_header_size = sizeof(ip4_header_t); // Just the IP4 header, no options.
	net->net_udp_header_size = sizeof(udp_header_t);

#if defined(NETWORK_IPV6_SUPPORTED)
	net->net_ip6_header_size = sizeof(ip6_header_t);
#endif

	net->net_offload_checksum = 0;	// We need to calculate all checksum in software for PPP.
 	net->interface_type = NetIF_PPP;
}

 void PPPInterfaceDeinitialize(network_interface_t  *net)
 {
	 if (0 == net)
	 {
		 return;
	 }

#if defined(NETWORK_IPV4_SUPPORTED)
		net->net_my_ip_addr = 0;
		net->net_gateway = 0;
		net->net_netmask = 0;

#if defined(NETWORK_DNS_SUPPORT)
				dns_remove_dependents(net, 0);
#endif // NETWORK_DNS_SUPPORT
#endif // NETWORK_IPV4_SUPPORTED

#if defined(NETWORK_IPV6_SUPPORTED)
		memset(net->net_my_link_local_ip6_address.bytes, 0, sizeof(ip6_address_t));
		memset(&(net->net_ipv6_gateway), 0, sizeof(ipv6_router_information_t));
		net->net_is_ipv6_ready = 0;
		net->net_ipv6_link_local_address_ready = 0;
		net->net_is_ipv6_initialized = 0;

#if defined(NETWORK_DNS_SUPPORT)
		dns_remove_dependents(net, 1);
#endif // NETWORK_DNS_SUPPORT
#endif // NETWORK_IPV6_SUPPORTED

		net->net_is_link_up = 0;
		net->net_is_ready = 0;
		net->net_is_configured = 0;

		net->net_mtu = NETWORK_DEFAULT_MTU;

#if defined(NETWORK_MDNS_SUPPORT)
		mdns_network_interface_down(net);
#endif
 }
#endif /* NETWORK_PPP_SUPPORTED */

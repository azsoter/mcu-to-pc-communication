/*
* raw_udp_handler.c
*
*  Created on: Nov 8, 2023
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2023-2025.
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
#include <network.h>
#include <datagram_proto.h>
#include <printing.h>

#if defined(SYSLOG_SUPPORT)
#include <syslog_internal.h>
#endif

#if defined(NETWORK_DNS_SUPPORT)
#include <dns_internal.h>
#endif

#if 0
// If the application does not have anything that uses RAW UDP packet, just define a function that always returns 'port not open'.
int process_udp_datagram(network_packet_info_t *np, uint8_t *input, int length, uint8_t *output, int output_length)
{
	return NETWORK_ERROR_PORT_NOT_OPEN;
}
#else
// This is a centralized location to hook up all pieces of code that use raw UDP packets (without the socket interface).
// If none of the clients match it MUST return NETWORK_ERROR_PORT_NOT_OPEN (in which case the caller may find a socket with a suitable port).
// Other return values: 0: Processing done, nothing to send back. Positive integer means the length of the response in output
// and negative numbers are errors (usually -1, but it should pass return values through from the individual handlers).
int process_udp_datagram(network_packet_info_t *np, uint8_t *input, int length, uint8_t *output, int output_length)
{
	int res;

#if defined(CONFIG_USE_DATAGRAM_BASED_TRANSPORT)
	if (datagram_handler_port == np->our_port)
	{
#if defined(NETWORK_IPV4_SUPPORTED)
		// In IPv4 UPD allows packets before the IP address is finalized (for DHCP, etc.).
		// Filter that out here.
		if ((0 == np->is_ipv6) && (0 == np->net->net_my_ip_addr))
		{
			return NETWORK_ERROR_PORT_NOT_OPEN;
		}
#endif
#if defined(NETWORK_IPV6_SUPPORTED)
		// This check is not necessary, the IPv6 handler already filters out packets (never reach UDP) before we have a valid IPv6 address.
		//if (np->is_ipv6 && !np->net->net_ipv6_link_local_address_ready)
		//{
		//	return NETWORK_ERROR_PORT_NOT_OPEN;
		//}
#endif
		res = ProcessDataGram(&dgHandler, np, (datagram_header_t *)input, length, output, output_length);

		// PRINTF("%s() res = %d\r\n",__FUNCTION__, res);

		if (0 < res)
		{
			NetStats.datagram_tx++;
		}

		return res;
	}
#endif // CONFIG_USE_DATAGRAM_BASED_TRANSPORT

#if defined(SYSLOG_SUPPORT)
	if (SYSLOG_UDP_PORT == np->our_port)
	{
#if defined(NETWORK_IPV4_SUPPORTED)
		// In IPv4 UPD allows packets before the IP address is finalized (for DHCP, etc.).
		// Filter that out here.
		if ((0 == np->is_ipv6) && (0 == np->net->net_my_ip_addr))
		{
			return NETWORK_ERROR_PORT_NOT_OPEN;
		}
#endif
		ProcessIncomingSyslogMessage(np, (char *)input, length, output, output_length);
		return 0;
	}
#endif

#if defined(NETWORK_DNS_SUPPORT)
	if (dns_client_port == np->our_port)
	{
#if defined(NETWORK_IPV4_SUPPORTED)
		// In IPv4 UPD allows packets before the IP address is finalized (for DHCP, etc.).
		// Filter that out here.
		if ((0 == np->is_ipv6) && (0 == np->net->net_my_ip_addr))
		{
			return NETWORK_ERROR_PORT_NOT_OPEN;
		}
#endif
		res = ProcessIncomingDNSResponse(np, (const dns_header_t *)input, length, output, output_length);
		return res;
	}
#endif

#if defined(NETWORK_MDNS_SUPPORT)
	if (NETWORK_MDNS_PORT == np->our_port)
	{
		res = ProcessIncomingMulticastDnsMessage(np, (const dns_header_t *)input, length, output, output_length);
		return res;

	}
#endif

	// Add checks for other services that use RAW UDP packets (no socket) here.

	return NETWORK_ERROR_PORT_NOT_OPEN;
}
#endif

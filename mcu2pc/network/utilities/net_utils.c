/*
* net_utils.c
*
*  Created on: Feb 11, 2021
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2021-2022.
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
#include <network.h>
#include <in.h>
#include <socket.h>
#include <net_utils.h>
#if defined(NETWORK_DNS_SUPPORT)
#include <dns.h>
#endif
#include <printing.h>

// Create a server listening on the specified port.
//
int tcp_server_socket(uint16_t port)
{
	int res, s;
	struct sockaddr_in address;

#if defined(NETWORK_IPV6_SUPPORTED)
	s = socket(AF_INET6, SOCK_STREAM, 0);
#else
	s = socket(AF_INET, SOCK_STREAM, 0);
#endif

	if (0 > s)
	{
		PRINTF("ERROR: %s, socket() call has returned %d\r\n", __FUNCTION__, s);
		return s;
	}

#if defined(NETWORK_IPV6_SUPPORTED)
	address.sin_family = AF_INET6;
	address.sin6_addr.s6_addr = in6addr_any;
#else
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_ANY);
#endif

	address.sin_port = htons(port);

	res = socket_bind(s, (struct sockaddr *)&address, sizeof(address));

	if (0 > res)
	{
		PRINTF("ERROR: %s, socket_bind(%d) returned=%d\r\n", __FUNCTION__, s, res);
		socket_close(s);
		return res;
	}

	res = socket_listen(s, 1);

	if (0 > res)
	{
		PRINTF("ERROR: %s, socket_listen(%d,1) returned=%d\r\n", __FUNCTION__, s, res);
		socket_close(s);
		return res;
	}

	return s;
}

int tcp_connect_to_server(const ip_address_t *ip, uint16_t our_port, uint16_t peer_port)
{
	struct sockaddr_in address;
	int is_ipv6 = is_ip_address_ipv6(ip);
	uint16_t family = is_ipv6 ? AF_INET6 : AF_INET;
	int s = socket(AF_INET, SOCK_STREAM, 0);
	int res;

	if (0 > s)
	{
		PRINTF("%s(): ERROR: s=%d\r\n", __FUNCTION__, s);
		return s;
	}

	memset(&address, 0, sizeof(address));
	address.sin_family = family;
	// address.sin_addr.s_addr = htonl(INADDR_ANY);
	address.sin_port = htons(our_port);

	res = socket_bind(s, (struct sockaddr *)&address, sizeof(address));

	if (0 > res)
	{
		PRINTF("%s(): ERROR: socket_bind() has returned=%d\r\n", __FUNCTION__, res);
		socket_close(s);
		return res;
	}

	memset(&address, 0, sizeof(address));
	address.sin_family = family;
	memcpy(&(address.sin_addr), ip, sizeof(ip_address_t));
	address.sin_port = htons(peer_port);

	res = socket_connect(s, (struct sockaddr *)&address, sizeof(address), 0);

	if (0 > res)
	{
		PRINTF("%s(): ERROR: socket_connect() has returned=%d\r\n", __FUNCTION__, res);
		socket_close(s);
		return res;
	}

	return s;
}

int string_to_ip(ip_address_t *ip, const char *str, size_t len)
{
	int res;

	if ((0 == ip) || (0 == str) || (0 == len))
	{
		return -1;
	}

	res = parse_ip_address(str, len, ip);

	if (0 == res)
	{
		return 0;
	}
#if defined(NETWORK_DNS_SUPPORT)
	res = dns_retrieve_host_address(ip, str, len, DEFAULT_DNS_QUERY_TIMEOUT);

	return res;
#else
	return -1;
#endif
}

int string0_to_ip(ip_address_t *ip, const char *str)
{
	if ((0 == ip) || (0 == str))
	{
		return -1;
	}

	return string_to_ip(ip, str, strlen(str));
}

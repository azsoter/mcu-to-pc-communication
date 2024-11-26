/*
* net_utils.c
*
*  Created on: Feb 11, 2021
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2021-2024.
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

#define VERBOSE_NETUTILS 1

#if defined(VERBOSE_NETUTILS)
#include <printing.h>
#endif

// Create a server listening on the specified port.
//
int tcp_server_socket(uint16_t port, int backlog)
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
#if defined(VERBOSE_NETUTILS)
		PRINTF("ERROR: %s, socket() call has returned %d\r\n", __FUNCTION__, s);
#endif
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
#if defined(VERBOSE_NETUTILS)
		PRINTF("ERROR: %s, socket_bind(%d) returned=%d\r\n", __FUNCTION__, s, res);
#endif
		socket_close(s);
		return res;
	}

	res = socket_listen(s, backlog);

	if (0 > res)
	{
#if defined(VERBOSE_NETUTILS)
		PRINTF("ERROR: %s, socket_listen(%d,1) returned=%d\r\n", __FUNCTION__, s, res);
#endif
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
#if defined(VERBOSE_NETUTILS)
		PRINTF("%s(): ERROR: s=%d\r\n", __FUNCTION__, s);
#endif
		return s;
	}

	memset(&address, 0, sizeof(address));
	address.sin_family = family;
	address.sin_port = htons(our_port);

	res = socket_bind(s, (struct sockaddr *)&address, sizeof(address));

	if (0 > res)
	{
#if defined(VERBOSE_NETUTILS)
		PRINTF("%s(): ERROR: socket_bind() has returned=%d\r\n", __FUNCTION__, res);
#endif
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
#if defined(VERBOSE_NETUTILS)
		PRINTF("%s(): ERROR: socket_connect() has returned=%d\r\n", __FUNCTION__, res);
#endif
		socket_close(s);
		return res;
	}

	return s;
}

// Set linger on/off and linger time.
//
int set_linger(int sd, int linger_time)
{
	int res;
	struct linger l;
	l.l_onoff = 1;
	l.l_linger = linger_time;
	res = setsockopt(sd, SOL_SOCKET, SO_LINGER, &l, sizeof(l));
	return res;
}

// Set parameters for keep alive.
//
int set_keepalive(int sd, int idle, int interval, int count)
{
	int ret = 0;
	int res;
	int tmp;
	tmp = 1;
	socklen_t ol = sizeof(int);


	tmp = 1;
	res = setsockopt(sd, SOL_SOCKET, SO_KEEPALIVE, &tmp, sizeof(int));
	ret = (0 > res) ? -1 : ret;


	tmp = idle;
	res = setsockopt(sd, IPPROTO_TCP, TCP_KEEPIDLE, &tmp, sizeof(int));
	ret = (0 > res) ? -1 : ret;


	tmp = interval;
	res = setsockopt(sd, IPPROTO_TCP, TCP_KEEPINTVL, &tmp, sizeof(int));
	ret = (0 > res) ? -1 : ret;

	tmp = count;
	res = setsockopt(sd, IPPROTO_TCP, TCP_KEEPCNT, &tmp, sizeof(int));
	ret = (0 > res) ? -1 : ret;

	return ret;
}
// ---------------------------------------------------------------------------------------------------------------------------
// Convert a local host name to an IP address.
// Host name is passed to this routine as an address + length.
// This function returns 0 on success and a negative number if it could not convert the name to an IP address.
//
static int local_name_to_ip(ip_address_t *ip, const char *str, size_t len)
{
	int it_is_me = 0;

	if ((0 == ip) || (0 == str) || (0 == len))
	{
		return -1;
	}

	if ((9 == len) && (0 == strncasecmp(str, "localhost", len)))
	{
		it_is_me = 1;
	}
#if defined(NETWORK_MDNS_SUPPORT)
	else
	{
		if ((len > 6) && (0 == strncasecmp(str + (len - 6), ".local", 6)))
		{
			if (mdns_is_name_ours(str, len))
			{
				it_is_me = 1;
			}
		}
	}
#endif

	if (it_is_me)
	{
#if defined(NETWORK_IPV6_SUPPORTED)
		*ip = LoopBackInterface.net_my_link_local_ip6_address;
		return 0;
#elif defined(NETWORK_IPV4_SUPPORTED)
		SET_IPv4_Addr(*ip, LoopBackInterface.net_my_ip_addr);
		return 0;
#endif
	}

	return -1; // If all else has failed just return failure.
}

// Connect to a server that is specified by name (or an IP address as a string).
// If the server name is actually a name (not an IP address) try to use IPv6 first
// but fall back to IPv4 if that fails (assuming both protocols are supported).
//
int tcp_connect_to_server_by_name(const char *server, size_t len, uint16_t our_port, uint16_t peer_port)
{
	int res;
	ip_address_t server_ip;

	if ((0 == server) || (0 == len) || (0 == peer_port))
	{
		return -1;
	}

	// Try to parse server as an IP address.
	res = parse_ip_address(server, len, &server_ip);

	if (0 != res)
	{
		// Support for the "[IPv6-address]" syntax.
		if (('[' == server[0]) && (']' == server[len - 1]))
		{
			res = parse_ipv6_address(server + 1, server + (len - 1), &server_ip);
		}
	}

	if (0 == res)
	{
		res = tcp_connect_to_server(&server_ip, our_port, peer_port);
		return res;
	}

	res = local_name_to_ip(&server_ip, server, len);

	if (0 == res)
	{
		res = tcp_connect_to_server(&server_ip, our_port, peer_port);
		return res;
	}

#if defined(NETWORK_MDNS_SUPPORT)
	if ((len > 6) && (0 == strncasecmp(server + (len - 6), ".local", 6)))
	{
#if defined(NETWORK_IPV6_SUPPORTED)
		res = mdns_retrieve_host_IPvX_address(&server_ip, 1, server, len, DEFAULT_DNS_QUERY_TIMEOUT);
		if (0 <= res)
		{
			res = tcp_connect_to_server(&server_ip, our_port, peer_port);
			if (0 <= res)
			{
				return res;
			}
		}
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
		res = mdns_retrieve_host_IPvX_address(&server_ip, 0, server, len, DEFAULT_DNS_QUERY_TIMEOUT);
		if (0 <= res)
		{
			res = tcp_connect_to_server(&server_ip, our_port, peer_port);
			if (0 <= res)
			{
				return res;
			}
		}
#endif
	}
#endif

#if defined(NETWORK_DNS_SUPPORT)
	// If DNS is supported assume that the string is a host name and try to retrieve an IP address from a DNS server.

#if defined(NETWORK_IPV6_SUPPORTED)
	// If IPv6 is supported first try to retrieve the server's IPv6 address and connect to it.
	res = dns_retrieve_host_IPvX_address(&server_ip, 1, server, len, DEFAULT_DNS_QUERY_TIMEOUT);
	if (0 == res)
	{
		res = tcp_connect_to_server(&server_ip, our_port, peer_port);
		if (0 <= res)
		{
			return res;
		}
	}
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
	// If we could not establish a connection using IPv6 but IPv4 is supported try to fall back on IPv4.
	res = dns_retrieve_host_IPvX_address(&server_ip, 0, server, len, DEFAULT_DNS_QUERY_TIMEOUT);
	if (0 == res)
	{
		res = tcp_connect_to_server(&server_ip, our_port, peer_port);
		return res;
	}
#endif

#endif

	// If we are here, there must have been some error, return the last one.
	return res;
}


// Convert s string passed to this function as and address + length to an IP address.
// This function returns 0 on success and a negative number on failure.
//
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

	res = local_name_to_ip(ip, str, len);
	if (0 == res)
	{
		return 0;
	}

#if defined(NETWORK_MDNS_SUPPORT)
	if ((len > 6) && (0 == strncasecmp(str + (len - 6), ".local", 6)))
	{
		res = mdns_retrieve_host_address(ip, str, len, DEFAULT_DNS_QUERY_TIMEOUT);
		if (0 <= res)
		{
			return 0;
		}
	}
#endif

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

/*
* net_utils.h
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

#ifndef NET_UTILS_H_
#define NET_UTILS_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <in.h>

extern int tcp_server_socket(uint16_t port, int backlog);
extern int tcp_connect_to_server(const ip_address_t *ip, uint16_t our_port, uint16_t peer_port);
extern int tcp_connect_to_server_by_name(const char *server, size_t len, uint16_t our_port, uint16_t peer_port);

extern int set_linger(int sd, int linger_time);
extern int set_keepalive(int sd, int idle, int interval, int count);

extern int parse_ipv4_address(const char *dotted, const char *end, void *ip);
extern int parse_ipv6_address(const char *str, const char *end, void *ip);

#if defined(NETWORK_IPV6_SUPPORTED) || defined(NETWORK_IPV4_SUPPORTED)
extern int parse_ip_address(const char *str, size_t length, ip_address_t *ip);
extern int parse_ip_address0(const char *str, ip_address_t *ip);
#endif

extern int string_to_ip(ip_address_t *ip, const char *str, size_t len);
extern int string0_to_ip(ip_address_t *ip, const char *str);

#undef IP_PARSER_TEST

#if defined(IP_PARSER_TEST)
extern void ip_parser_test(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* NET_UTILS_H_ */

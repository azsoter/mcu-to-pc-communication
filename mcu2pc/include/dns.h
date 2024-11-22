/*
* dns.h
*
*  Created on: Sep 12, 2024
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2024.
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
#ifndef DNS_H_
#define DNS_H_
#ifdef __cplusplus
extern "C" {
#endif

#include <network_config.h>
#include <network.h>

#if defined(NETWORK_DNS_SUPPORT)

// Add a DNS server to the list of DNS servers.
// Servers are specified by their IP address.
// A network interface is provided since some addresses (e.g. IPv6 Link-local) are only accessible over a certain interface,
// so there is no point trying to send queries over some other interface.
// Lifetime is in seconds. 0 Means already expired. All ones (0xFFFFFFFF) means never expire.
//
extern int record_dns_server(const ip_address_t *ip, uint32_t lifetime, const network_interface_t *net);

extern int dns_retrieve_host_address(ip_address_t *host_ip, const char *hostname, size_t hostname_length, uint32_t query_timeout_ms);

extern int dns_retrieve_host_IPvX_address(ip_address_t *host_ip, int ipv6_addr, const char *hostname, size_t hostname_length, uint32_t query_timeout_ms);

extern int dns_init(void);

#endif // NETWORK_DNS_SUPPORT

#if defined(NETWORK_MDNS_SUPPORT)
extern int mdns_retrieve_host_address(ip_address_t *host_ip, const char *hostname, size_t hostname_length, uint32_t query_timeout_ms);
extern int mdns_set_our_hostname(const uint8_t *name, int name_length);
extern int mdns_get_our_hostname(uint8_t *buffer);
extern int mdns_is_name_ours(const char *name, int name_length);
extern int mdns_init(void);
#endif // NETWORK_MDNS_SUPPORT

#ifdef __cplusplus
}
#endif

#endif // DNS_H_

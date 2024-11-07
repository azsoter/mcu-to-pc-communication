/*
* mdns.c
*
*  Created on: Oct 30, 2024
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
#include <network_config.h>

#if defined(NETWORK_MDNS_SUPPORT)

#if !defined(NETWORK_DNS_SUPPORT)
#error In order to have mDNS DNS support also must be turned on.
#endif
// https://datatracker.ietf.org/doc/html/rfc6762

#include <string.h>
#include <os_sys.h>
#include <dns.h>
#include <dns_internal.h>
#include <printing.h>

// #define MDNS_VERBOSE 1

#define MDNS_TTL_SECONDS 120
#if !defined(NETWORK_OUR_HOSTNAME)
#define NETWORK_OUR_HOSTNAME { 0 }
#endif

uint8_t local_hostname[64] = NETWORK_OUR_HOSTNAME;
const uint8_t dot_local_domain[7] = { 5, 'l', 'o', 'c', 'a', 'l', 0 };
const uint8_t in_addr_arpa_domain[14] = { 7, 'i','n','-','a','d','d','r',4,'a','r','p','a', 0 };
const uint8_t ip6_arpa_domain[10] = { 3, 'i','p','6',4,'a','r','p','a', 0 };

#if 0
// Returns non-zero if names match.
int mdns_check_our_name(const uint8_t *p)
{
	if (local_hostname[0] == p[0])
	{
		if (0 == memcmp(local_hostname + 1, p + 1, p[0]))
		{
			return (0 == memcmp(dot_local_domain, p + p[0] + 1, sizeof(dot_local_domain)));
		}
	}
    return 0;
}
#else
int mdns_check_our_name(const uint8_t *p)
{
	if (0 == local_hostname[0])	// Our name is not set, so it cannot match.
	{
		return 0;
	}

	if (dns_are_labels_equal(p, local_hostname))
	{
		return dns_are_domains_equal(p + p[0] + 1, dot_local_domain);
	}

	return 0;
}

int mdns_check_our_address(network_interface_t *net, const uint8_t *p, const uint8_t *end)
{
	int i;
	int d;
#if defined(NETWORK_IPV6_SUPPORTED)
	ip6_address_t addr6;
#endif
#if defined(NETWORK_IPV4_SUPPORTED)
	ip4_address_t addr4 = 0;
	if (dns_are_domains_equal(end - sizeof(in_addr_arpa_domain), in_addr_arpa_domain))
	{
#if defined(MDNS_VERBOSE)
		PUTS("IN-ADDR.ARPA\r\n");
		HEXDUMP(p, end - p);
#endif
		for (i = 0; i < 4; i++)
		{
			d = dns_label_to_number(p);
			if (0 > d)
			{
				return 0;
			}
			addr4 = (addr4 >> 8) + (((uint32_t)d) << 24);
			p = p + p[0] + 1;
		}

		if (p != (end - sizeof(in_addr_arpa_domain)))
		{
			return 0;
		}

		//PRINTF("IPv4 = %08x\r\n", addr4);
		print_ip4_address(addr4, "mDNS is looking for");
#if 0
		if (addr4 == net->net_my_ip_addr)
#else
		if (is_ip4_address_ours(net, addr4))
#endif
		{
			return 1;
		}
		return 0;
	}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	if (dns_are_domains_equal(end - sizeof(ip6_arpa_domain), ip6_arpa_domain))
	{
#if defined(MDNS_VERBOSE)
		PUTS("IP6.ARPA\r\n");
		HEXDUMP(p, end - p);
#endif
		for (i = 0; i < 16; i++)
		{
			d = dns_label_to_hex_digit(p);
			if (0 > d)
			{
				return 0;
			}
			p = p + p[0] + 1;
			addr6.bytes[15 - i] = (uint8_t)d;

			d = dns_label_to_hex_digit(p);
			if (0 > d)
			{
				return 0;
			}
			p = p + p[0] + 1;
			addr6.bytes[15 - i] |= (((uint8_t)d) << 4);
		}

		if (p != (end - sizeof(ip6_arpa_domain)))
		{
			return 0;
		}

		print_any_ip_address((ip_address_t *)(&addr6), "mDNS is looking for");
#if 0
		if (ip6address_equal(&(net->net_my_link_local_ip6_address), &addr6))
		{
			return 1;
		}
#if !defined(IPV6_LINK_LOCAL_ONLY)
		else if (net->net_ipv6_gateway.is_valid && net->net_ipv6_gateway.ipv6_slaac_address_ready)
		{
			return ip6address_equal(&(net->net_ipv6_gateway.my_ipv6_slaac_address), &addr6);
		}
#endif
#else
	return is_ip6_address_ours(net, &addr6);
#endif
	}
#endif

	return 0;
}
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
int mdns_append_A_response(uint8_t *output, const uint8_t *name, int name_length, uint32_t ttl, ip4_address_t address)
{
	uint8_t *op = output;
	memcpy(op, name, name_length);
	op += name_length;
	*op++ = (uint8_t)((DNS_RR_TYPE_A) >> 8);
	*op++ = (uint8_t)(DNS_RR_TYPE_A);
	*op++ = (uint8_t)((DNS_QCLASS_IN | MDNS_CASH_FLUSH) >> 8);
	*op++ = (uint8_t)(DNS_QCLASS_IN | MDNS_CASH_FLUSH);
	*op++ = (uint8_t)(ttl >> 24);
	*op++ = (uint8_t)(ttl >> 16);
	*op++ = (uint8_t)(ttl >> 8);
	*op++ = (uint8_t)ttl;
	*op++ = 0; // Address size MSB.
	*op++ = 4; // Address size LSB.
	*op++ = (uint8_t)(address >> 24);
	*op++ = (uint8_t)(address >> 16);
	*op++ = (uint8_t)(address >> 8);
	*op++ = (uint8_t)(address);
	return op - output;
}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
int mdns_append_AAAA_response(uint8_t *output, const uint8_t *name, int name_length, uint32_t ttl, const ip6_address_t *address)
{
	uint8_t *op = output;
	memcpy(op, name, name_length);
	op += name_length;
	*op++ = (uint8_t)((DNS_RR_TYPE_AAAA) >> 8);
	*op++ = (uint8_t)(DNS_RR_TYPE_AAAA);
	*op++ = (uint8_t)((DNS_QCLASS_IN | MDNS_CASH_FLUSH) >> 8);
	*op++ = (uint8_t)(DNS_QCLASS_IN | MDNS_CASH_FLUSH);
	*op++ = (uint8_t)(ttl >> 24);
	*op++ = (uint8_t)(ttl >> 16);
	*op++ = (uint8_t)(ttl >> 8);
	*op++ = (uint8_t)ttl;
	*op++ = 0; // Address size MSB.
	*op++ = 16; // Address size LSB.
	memcpy(op, address, sizeof(ip6_address_t));
	op += 16;
	return op - output;
}
#endif

int mdns_append_ptr_response_our_name(uint8_t *output, const uint8_t *name, int name_length, uint32_t ttl)
{
	uint8_t *op = output;
	uint32_t data_length;

	if (0 == local_hostname[0])	// Our name is not set, don't send it.
	{
		return 0;
	}

	data_length = local_hostname[0] + 1 + sizeof(dot_local_domain);
	memcpy(op, name, name_length);
	op += name_length;
	*op++ = (uint8_t)((DNS_RR_TYPE_PTR) >> 8);
	*op++ = (uint8_t)(DNS_RR_TYPE_PTR);
	*op++ = (uint8_t)((DNS_QCLASS_IN) >> 8);
	*op++ = (uint8_t)(DNS_QCLASS_IN);
	*op++ = (uint8_t)(ttl >> 24);
	*op++ = (uint8_t)(ttl >> 16);
	*op++ = (uint8_t)(ttl >> 8);
	*op++ = (uint8_t)ttl;
	*op++ = (uint8_t)(data_length >> 8); // Size MSB.
	*op++ = (uint8_t)data_length;		 // Size LSB.
	memcpy(op, local_hostname, local_hostname[0] + 1);
	memcpy(op + local_hostname[0] + 1, dot_local_domain, sizeof(dot_local_domain));
	op += data_length;
	return op - output;
}

int ProcessIncomingMulticastDNSResponse(network_packet_info_t *np, const dns_header_t *dh, int length, uint8_t *output, int output_length)
{
	uint16_t flags, qdcount, ancount;
	dns_header_t *oh = (dns_header_t *)output;
	uint8_t *op = output + sizeof(dns_header_t);
	uint16_t rcount = 0;
	const uint8_t *p;
	const uint8_t *end;
	const uint8_t *name;
	int name_length;
	int len;
	uint16_t query_type, query_class;
	uint16_t unicast_response_ok = MDNS_UNICAST_RESPONSE_DESIRED_BIT;
	int is_match;
	int i;

	flags = ntohs(dh->flags);

	if (DNS_HEADER_QR == (flags & DNS_HEADER_QR))
	{
		// It is a response.
		return -1;
	}

	qdcount = ntohs(dh->qdcount);
	ancount = ntohs(dh->ancount);

#if defined(MDNS_VERBOSE)
	PRINTF("%s() qdcount = %u ancount=%u\r\n", __FUNCTION__, qdcount, ancount);
	HEXDUMP(dh, length);
#endif

	p = (const uint8_t *)(dh + 1);
	end = ((const uint8_t *)(dh)) + length;

	for (i = 0; i < qdcount; i++) // Process queries.
	{
		if (p >= end)
		{
			return -1;
		}

		name = p;
		p = dns_skip_name(p, end);

		if ((p + 4) > end)
		{
			return -1;
		}

		name_length = p - name;
		query_type = (256 *p[0]) + p[1];
		query_class = (256 *p[2]) + p[3];
		p += 4;

#if defined(MDNS_VERBOSE)
			PRINTF("type = 0x%04x, class = 0x%04x\r\n", query_type, query_class);
#endif

		if (DNS_QCLASS_IN != (MDNS_CLASS_MASK & query_class))
		{
			continue;
		}

		if ((DNS_RR_TYPE_A == query_type) || (DNS_RR_TYPE_AAAA == query_type) || (DNS_RR_TYPE_ANY == query_type))
		{
			is_match = mdns_check_our_name(name);

			if (is_match)
			{
#if defined(NETWORK_IPV4_SUPPORTED)
				if ((DNS_RR_TYPE_A == query_type) || (DNS_RR_TYPE_ANY == query_type))
				{
					op += mdns_append_A_response(op, name, name_length, MDNS_TTL_SECONDS, np->net->net_my_ip_addr);
					rcount += 1;
					unicast_response_ok &= (MDNS_UNICAST_RESPONSE_DESIRED_BIT & query_class);
				}
#endif
#if defined(NETWORK_IPV6_SUPPORTED)
				if ((DNS_RR_TYPE_AAAA == query_type) || (DNS_RR_TYPE_ANY == query_type))
				{
#if !defined(IPV6_LINK_LOCAL_ONLY)
					if (np->net->net_ipv6_gateway.is_valid && np->net->net_ipv6_gateway.ipv6_slaac_address_ready)
					{
						op += mdns_append_AAAA_response(op, name, name_length, MDNS_TTL_SECONDS, &(np->net->net_ipv6_gateway.my_ipv6_slaac_address));
						rcount += 1;
					}
#endif
					// No checks are performed for the link-local address validity.
					// The assumption is that if we are here it must be working.
					op += mdns_append_AAAA_response(op, name, name_length, MDNS_TTL_SECONDS, &(np->net->net_my_link_local_ip6_address));
					rcount += 1;
					unicast_response_ok &= (MDNS_UNICAST_RESPONSE_DESIRED_BIT & query_class);
				}
#endif
			}
		}

		if (DNS_RR_TYPE_PTR == query_type)
		{
			if (mdns_check_our_address(np->net, name, name + name_length))
			{
				// PUTS("Answer PTR.\r\n");
				len = mdns_append_ptr_response_our_name(op, name, name_length, MDNS_TTL_SECONDS);
				if (0 != len)
				{
					op += len;
					rcount += 1;
					unicast_response_ok &= (MDNS_UNICAST_RESPONSE_DESIRED_BIT & query_class);
				}
			}
		}
	}

	if (0 != rcount)
	{
		memset(oh, 0, sizeof(dns_header_t));
		oh->id = dh->id;
		oh->flags = htons((DNS_HEADER_QR | DNS_HEADER_AA));
		oh->ancount = htons(rcount);
#if defined(MDNS_VERBOSE)
		PUTS("\r\nResponse:\r\n");
		HEXDUMP(output, op-output);
#endif
		// The default behavior when we return some output is to send it back to where the incoming packet came from.
		// If we want a multicast response we need to patch some addresses so that the response is sent from our IP/MAC address
		// to the appropriate multicast address instead.
		if (!np->is_unicast)
		{
			if (NETWORK_MDNS_PORT != np->peer_port) // Question wasn't send from an mDNS port, don't broadcast the response.
			{
				// We must send a unicast answer.
				unicast_response_ok = 1;
			}
#if defined(NETWORK_IPV6_SUPPORTED)
			if (np->is_ipv6 && (0 == unicast_response_ok))
			{
				np->peer_ip = np->our_ip;	// This will cause the response to be sent to the same broadcast address that was used to reach us.
#if defined(NETWORK_ETHERNET_SUPPORTED)
				if (NetIF_Ethernet == np->net->interface_type)
				{
					ipv6_fill_multicast_mac_address(&(np->peer_ip), np->peer_mac.bytes);
				}
#endif
				// Our IP address will be set automatically before sending a response.
			}

#endif
#if defined(NETWORK_IPV4_SUPPORTED)
			if (!np->is_ipv6)
			{
				if (0 == unicast_response_ok)
				{
					SET_IPv4_Addr(np->peer_ip, MDNS_IPV4_ADDRESS);
#if defined(NETWORK_ETHERNET_SUPPORTED)
					if (NetIF_Ethernet == np->net->interface_type)
					{
						np->peer_mac.bytes[0] = 0x01; // IPv4 multicast.
						np->peer_mac.bytes[1] = 0x00;
						np->peer_mac.bytes[2] = 0x5e;
						np->peer_mac.bytes[3] = (uint8_t)((MDNS_IPV4_ADDRESS) >> 16);
						np->peer_mac.bytes[4] = (uint8_t)((MDNS_IPV4_ADDRESS) >> 8);
						np->peer_mac.bytes[5] = (uint8_t)(MDNS_IPV4_ADDRESS);
					}
#endif
				}
				SET_IPv4_Addr(np->our_ip, np->net->net_my_ip_addr);
			}
#endif
#if defined(NETWORK_ETHERNET_SUPPORTED)
			if (NetIF_Ethernet == np->net->interface_type)
			{
				np->our_mac = np->net->net_my_hw_addr;
			}
#endif
		}
		return op - output;
	}

	return 0;
}

#endif

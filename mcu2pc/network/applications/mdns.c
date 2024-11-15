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
// Multicast DNS:	https://datatracker.ietf.org/doc/html/rfc6762
// DNS IPv6:		https://datatracker.ietf.org/doc/html/rfc1886
// DNS-SD:			https://datatracker.ietf.org/doc/html/rfc6763
// DNS SRV:			https://datatracker.ietf.org/doc/html/rfc2782
// http://www.multicastdns.org/
// http://www.dns-sd.org/

#include <string.h>
#include <os_sys.h>
#include <dns.h>
#include <dns_internal.h>
#include <managed_buffers.h>
#include <buffer_utilities.h>
#include <net_interface.h>
#include <network_routing.h>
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
const uint8_t services_dns_sd_udp_local_domain[30] = { 9,'_','s','e','r','v','i','c','e','s', 7,'_','d','n','s','-','s','d',
													 4,'_','u','d','p', 5, 'l', 'o', 'c', 'a', 'l', 0 };
const uint8_t http_tcp_local_domain[18] = { 5, '_','h','t','t', 'p', 4, '_','t','c','p', 5, 'l', 'o', 'c', 'a', 'l', 0 };
const uint8_t device_info_tcp_local_domain[25] = {12, '_','d','e','v','i','c','e','-','i','n','f','o',4,'_','t','c','p',
												   5, 'l', 'o', 'c', 'a', 'l', 0 };

const uint8_t txtvers1[10] = { 9, 't','x','t','v','e','r','s','=','1' };

int mdns_ok_to_respond(const network_interface_t *net)
{
	return (0 != local_hostname[0]) && (net->net_mds_probing_done && !net->net_local_hostname_duplicate);
}

// Check if a label is our (configured) hostname.
//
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

// Textual address check for reverse lookups, e.g. 192.168.0.1 as 1.0.168.192.in-addr.arpa.
//
int mdns_check_our_address(const network_interface_t *net, const uint8_t *p, const uint8_t *end)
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
		if (is_ip4_address_ours(net, addr4))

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

		return is_ip6_address_ours(net, &addr6);
	}
#endif

	return 0;
}

#if defined(NETWORK_IPV6_SUPPORTED)
int mdns_is_AAAA_ours(const network_interface_t *net, const uint8_t *p)
{
	ip6_address_t addr6;
	memcpy(&addr6, p, sizeof(ip6_address_t)); // Copy for alignment.
	return is_ip6_address_ours(net, &addr6);
}
#endif

#define RESPONSE_HEADER_SIZE 10

int dns_append_response_header(uint8_t *p, uint16_t rr_type, uint16_t rr_class, uint32_t ttl, uint16_t data_length)
{
	*p++ = (uint8_t)(rr_type >> 8);
	*p++ = (uint8_t)rr_type;
	*p++ = (uint8_t)(rr_class >> 8);
	*p++ = (uint8_t)rr_class;
	*p++ = (uint8_t)(ttl >> 24);
	*p++ = (uint8_t)(ttl >> 16);
	*p++ = (uint8_t)(ttl >> 8);
	*p++ = (uint8_t)ttl;
	*p++ = (uint8_t)(data_length >> 8); // Address size MSB.
	*p++ = (uint8_t)data_length;
	return RESPONSE_HEADER_SIZE;

}

#if defined(NETWORK_IPV4_SUPPORTED)
int mdns_append_A_response(uint8_t *output, const uint8_t *name, int name_length, uint32_t ttl, ip4_address_t address)
{
	uint8_t *op = output;
	if (0 != name_length)	// name_length==0 means the name has been appended already.
	{
		memcpy(op, name, name_length);
		op += name_length;
	}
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
	if (0 != name_length)	// name_length==0 means the name has been appended already.
	{
		memcpy(op, name, name_length);
		op += name_length;
	}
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

// --------------------------------------------------------------------------------------------------------------------
#define MDNS_ADD_ANSWER_A				0x00000001
#define MDNS_ADD_ANSWER_AAAA			0x00000002
#define MDNS_ADD_ANSWER_SRV				0x00000004
#define MDNS_ADD_ANSWER_SERVICES		0x00000008
#define MDNS_ADD_ANSWER_HTTP_TCP		0x00000010
#define MDNS_ADD_ANSWER_DEVICE_INFO		0x00000020

uint16_t dns_calculate_compressed_pointer(int ix)
{
	return (uint16_t)(ix | (256 * DNS_COMPRESSED_NAME_POINTER_BITS_MASK));
}

int dns_attempt_to_store_compressed_offset(uint8_t *msg, int *ix, int length, uint16_t *first_mention)
{
	if (0 != *first_mention)
	{
		if ((length - (*ix)) < 2)
		{
			return -1;
		}
		msg[(*ix)++] = (uint8_t)((*first_mention) >> 8);
		msg[(*ix)++] = (uint8_t)(*first_mention);
		return 2;
	}

	*first_mention = (uint16_t)(((*ix)) | (256 * DNS_COMPRESSED_NAME_POINTER_BITS_MASK));
	return 0;
}

int mdns_append_our_name(uint8_t *msg, int ix, int length, uint16_t *first_mention)
{
	int res;
	int len;

	res = dns_attempt_to_store_compressed_offset(msg, &ix, length, first_mention);

	if (0 != res)
	{
		return res;
	}

	len = ((local_hostname[0] + 1) + sizeof(dot_local_domain));

	if ((length - ix) < len)
	{
		return -1;
	}

	memcpy(msg + ix, local_hostname, local_hostname[0] + 1);
	memcpy(msg + ix + local_hostname[0] + 1, dot_local_domain, sizeof(dot_local_domain));
	return len;
}

int mdns_add_answers(const network_interface_t *net, uint32_t flags, uint8_t *msg, int start_ix, int length, uint32_t ttl, uint16_t *rcount)
{
	int res;
	int ix = start_ix;
	uint16_t data_length;
	uint16_t our_name_first_mention = 0;
	uint16_t http_tcp_local_first_mention = 0;
	uint16_t device_info_first_mention = 0;
	uint16_t tmp16;

	if (0 == local_hostname[0])	// Our name is not set, don't send anything.
	{
		return 0;
	}

	if (0 != (flags & MDNS_ADD_ANSWER_DEVICE_INFO))
	{
		data_length = local_hostname[0] + 1 + 2;

		if ((length - ix) < (sizeof(device_info_tcp_local_domain) + RESPONSE_HEADER_SIZE + data_length))
		{
			return -1;
		}

		device_info_first_mention  = dns_calculate_compressed_pointer(ix);
		memcpy(msg + ix, device_info_tcp_local_domain, sizeof(device_info_tcp_local_domain));
		ix += sizeof(device_info_tcp_local_domain);
		ix += dns_append_response_header(msg + ix, DNS_RR_TYPE_PTR, DNS_QCLASS_IN, ttl, data_length);

		tmp16 = dns_calculate_compressed_pointer(ix);
		memcpy(msg + ix, local_hostname, local_hostname[0] + 1);
		ix += local_hostname[0] + 1;
		msg[ix++] = (uint8_t)(device_info_first_mention >> 8);
		msg[ix++] = (uint8_t)device_info_first_mention;

		*rcount += 1;	// Increment number of answers.

		data_length = sizeof(txtvers1);
		if ((length - ix) < (2 + RESPONSE_HEADER_SIZE + data_length))
		{
			return -1;
		}

		msg[ix++] = (uint8_t)(tmp16 >> 8);
		msg[ix++] = (uint8_t)tmp16;

		ix += dns_append_response_header(msg + ix, DNS_RR_TYPE_TXT, DNS_QCLASS_IN, ttl, data_length);
		memcpy(msg + ix, txtvers1, sizeof(txtvers1));
		ix += sizeof(txtvers1);

		*rcount += 1;	// Increment number of answers.

		data_length = 6 + local_hostname[0] + 1 + sizeof(dot_local_domain);

		if ((length - ix) < (2 + RESPONSE_HEADER_SIZE + data_length))
		{
			return -1;
		}

		msg[ix++] = (uint8_t)((tmp16) >> 8);
		msg[ix++] = (uint8_t)(tmp16);
		ix += dns_append_response_header(msg + ix, DNS_RR_TYPE_SRV, DNS_QCLASS_IN, ttl, data_length);
		msg[ix++] = (uint8_t)(0 >> 8); // Priority MSB.
		msg[ix++] = (uint8_t)0;		   // Priority LSB.
		msg[ix++] = (uint8_t)(0 >> 8); // Weight MSB.
		msg[ix++] = (uint8_t)0;		   // Weight LSB.
		msg[ix++] = (uint8_t)0;		   // Port MSB
		msg[ix++] = (uint8_t)0;		   // Port LSB.
		our_name_first_mention = dns_calculate_compressed_pointer(ix);
		memcpy(msg + ix, local_hostname, local_hostname[0] + 1);
		ix += local_hostname[0] + 1;
		memcpy(msg + ix, dot_local_domain, sizeof(dot_local_domain));
		ix += sizeof(dot_local_domain);
		*rcount += 1;	// Increment number of answers.
	}

	if (0 != (flags & MDNS_ADD_ANSWER_SERVICES))
	{
		data_length = sizeof(http_tcp_local_domain);
		if ((length - ix) < (sizeof(services_dns_sd_udp_local_domain) + RESPONSE_HEADER_SIZE + data_length))
		{
			return -1;
		}
		tmp16 = dns_calculate_compressed_pointer(ix);
		memcpy(msg + ix, services_dns_sd_udp_local_domain, sizeof(services_dns_sd_udp_local_domain));
		ix += sizeof(services_dns_sd_udp_local_domain);
		ix += dns_append_response_header(msg + ix, DNS_RR_TYPE_PTR, DNS_QCLASS_IN, ttl, data_length);
		http_tcp_local_first_mention = dns_calculate_compressed_pointer(ix);
		memcpy(msg + ix, http_tcp_local_domain, sizeof(http_tcp_local_domain));
		ix += sizeof(http_tcp_local_domain);
		*rcount += 1;	// Increment number of answers.

		data_length = sizeof(device_info_tcp_local_domain);
		if ((length - ix) < (2 + RESPONSE_HEADER_SIZE + data_length))
		{
			return -1;
		}
		msg[ix++] = (uint8_t)(tmp16 >> 8);
		msg[ix++] = (uint8_t)tmp16;
		ix += dns_append_response_header(msg + ix, DNS_RR_TYPE_PTR, DNS_QCLASS_IN, ttl, data_length);
		memcpy(msg + ix, device_info_tcp_local_domain, sizeof(device_info_tcp_local_domain));
		ix += sizeof(device_info_tcp_local_domain);
		*rcount += 1;	// Increment number of answers.
	}

	if (0 != (flags & MDNS_ADD_ANSWER_HTTP_TCP))
	{
		data_length =  local_hostname[0] + 1 + 2;
		if ((length - ix) < (sizeof(http_tcp_local_domain) +  + RESPONSE_HEADER_SIZE + data_length))
		{
			return -1;
		}
		http_tcp_local_first_mention = dns_calculate_compressed_pointer(ix);
		memcpy(msg + ix, http_tcp_local_domain, sizeof(http_tcp_local_domain));
		ix += sizeof(http_tcp_local_domain);
		ix += dns_append_response_header(msg + ix, DNS_RR_TYPE_PTR, DNS_QCLASS_IN, ttl, data_length);
		tmp16 = dns_calculate_compressed_pointer(ix);
		memcpy(msg + ix, local_hostname, local_hostname[0] + 1);
		ix += local_hostname[0] + 1;
		msg[ix++] = (uint8_t)(http_tcp_local_first_mention>> 8);
		msg[ix++] = (uint8_t)http_tcp_local_first_mention;
		*rcount += 1;	// Increment number of answers.

		data_length = sizeof(txtvers1);
		if ((length - ix) < (2 +  + RESPONSE_HEADER_SIZE + data_length))
		{
			return -1;
		}
		msg[ix++] = (uint8_t)((tmp16) >> 8);
		msg[ix++] = (uint8_t)(tmp16);
		ix += dns_append_response_header(msg + ix, DNS_RR_TYPE_TXT, DNS_QCLASS_IN, ttl, data_length);
		memcpy(msg + ix, txtvers1, sizeof(txtvers1));
		ix += sizeof(txtvers1);
		*rcount += 1;	// Increment number of answers.

		data_length = 6 + local_hostname[0] + 1 + sizeof(dot_local_domain);
		if ((length - ix) < (2 +  + RESPONSE_HEADER_SIZE + data_length))
		{
			return -1;
		}
		msg[ix++] = (uint8_t)((tmp16) >> 8);
		msg[ix++] = (uint8_t)(tmp16);
		ix += dns_append_response_header(msg + ix, DNS_RR_TYPE_SRV, DNS_QCLASS_IN, ttl, data_length);
		msg[ix++] = (uint8_t)(0 >> 8); // Priority MSB.
		msg[ix++] = (uint8_t)0;		   // Priority LSB.
		msg[ix++] = (uint8_t)(0 >> 8); // Weight MSB.
		msg[ix++] = (uint8_t)0;		   // Weight LSB.
		msg[ix++] = (uint8_t)((HTTP_SERVER_PORT) >> 8);
		msg[ix++] = (uint8_t)(HTTP_SERVER_PORT);
		our_name_first_mention = dns_calculate_compressed_pointer(ix);
		memcpy(msg + ix, local_hostname, local_hostname[0] + 1);
		ix += local_hostname[0] + 1;
		memcpy(msg + ix, dot_local_domain, sizeof(dot_local_domain));
		ix += sizeof(dot_local_domain);
		*rcount += 1;	// Increment number of answers.
	}

#if defined(NETWORK_IPV4_SUPPORTED)
	if ((0 != (flags & MDNS_ADD_ANSWER_A)) && NetInterface_IsIpv4Up(net))
	{
		res = mdns_append_our_name(msg, ix, length, &our_name_first_mention);
		if (0 > res)
		{
			return -1;
		}

		ix += res;

		if ((ix + (RESPONSE_HEADER_SIZE + 4)) >= length)
		{
			return -1;
		}
		res = mdns_append_A_response(&(msg[ix]), 0, 0, ttl, net->net_my_ip_addr);
		ix += res;
		*rcount += 1;	// Increment number of answers.
	}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	if (0 != (flags & MDNS_ADD_ANSWER_AAAA))
	{
		if (NetInterface_HasIpv6LocalAddress(net))
		{
			res = mdns_append_our_name(msg, ix, length, &our_name_first_mention);
			if (0 > res)
			{
				return -1;
			}

			ix += res;

			if ((ix + (RESPONSE_HEADER_SIZE + 16)) >= length)
			{
				return -1;
			}

			res = mdns_append_AAAA_response(&(msg[ix]), 0, 0, ttl, &(net->net_my_link_local_ip6_address));
			ix += res;
			*rcount += 1;	// Increment number of answers.
		}

#if !defined(IPV6_LINK_LOCAL_ONLY)
		if (NetInterface_HasIpv6SlaacAddress(net))
		{
			res = mdns_append_our_name(msg, ix, length, &our_name_first_mention);
			if (0 > res)
			{
				return -1;
			}

			ix += res;

			if ((ix + (RESPONSE_HEADER_SIZE + 16)) >= length)
			{
				return -1;
			}

			res =  mdns_append_AAAA_response(&(msg[ix]), 0, 0, ttl, &(net->net_ipv6_gateway.my_ipv6_slaac_address));
			ix += res;
			*rcount += 1;	// Increment number of answers.
		}
#endif
	}
#endif
	return ix - start_ix;
}
// --------------------------------------------------------------------------------------------------------------------
// Process an mDNS query.
//
int ProcessMDnsQuery(network_packet_info_t *np, const dns_header_t *dh, int length, uint8_t *output, int output_length)
{
	uint16_t flags, qdcount, ancount;
	dns_header_t *oh = (dns_header_t *)output;
	uint8_t *op = output + sizeof(dns_header_t);
	uint16_t rcount = 0;
	const uint8_t *p;
	const uint8_t *end;
	uint8_t name[DNS_DOMAIN_BUFFER_SIZE];
	int name_start;
	int name_length;
	int len;
	uint16_t query_type, query_class;
	// uint16_t unicast_response_ok = MDNS_UNICAST_RESPONSE_DESIRED_BIT;
	int unicast_peer;
	int is_match;
	int res;
	int i;
	uint32_t ttl;

	flags = ntohs(dh->flags);

	if (DNS_HEADER_QR == (flags & DNS_HEADER_QR))
	{
		// It is a response.
		return -1;
	}

	if (np->is_unicast)
	{
		return -1;
	}

	unicast_peer = (NETWORK_MDNS_PORT != np->peer_port);
	ttl = unicast_peer ? 10 : MDNS_TTL_SECONDS;

	qdcount = ntohs(dh->qdcount);
	ancount = ntohs(dh->ancount);

#if defined(MDNS_VERBOSE)
	PRINTF("%s() qdcount = %u ancount=%u\r\n", __FUNCTION__, qdcount, ancount);
	HEXDUMP(dh, length);
#endif

	if (unicast_peer && (1 != qdcount))	// We don't support multiple queries in unicast DNS queries.
	{
		return -1;
	}

	p = (const uint8_t *)(dh + 1);
	end = ((const uint8_t *)(dh)) + length;

	for (i = 0; i < qdcount; i++) // Process queries.
	{
		if (p >= end)
		{
			return -1;
		}

		name_start = p - (const uint8_t *)dh;

		p = dns_skip_name(p, end);

		if ((p + 4) > end)
		{
			return -1;
		}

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
			name_length = dns_uncompress_domain((const uint8_t *)dh, name_start, length, name);
			if (0 >= name_length) // We could not uncompress the name, so skip this question.
			{
				continue;
			}

			is_match = mdns_check_our_name(name);

			if (is_match)
			{
#if defined(NETWORK_IPV4_SUPPORTED)
				if ((DNS_RR_TYPE_A == query_type) || (DNS_RR_TYPE_ANY == query_type))
				{
					if (NetInterface_IsIpv4Up(np->net))
					{
						op += mdns_append_A_response(op, name, name_length, ttl, np->net->net_my_ip_addr);
						rcount += 1;
						//unicast_response_ok &= (MDNS_UNICAST_RESPONSE_DESIRED_BIT & query_class);
					}
				}
#endif
#if defined(NETWORK_IPV6_SUPPORTED)
				if ((DNS_RR_TYPE_AAAA == query_type) || (DNS_RR_TYPE_ANY == query_type))
				{
					if (NetInterface_HasIpv6LocalAddress(np->net))
					{
						op += mdns_append_AAAA_response(op, name, name_length, ttl, &(np->net->net_my_link_local_ip6_address));
						rcount += 1;
					}

#if !defined(IPV6_LINK_LOCAL_ONLY)
					if (NetInterface_HasIpv6SlaacAddress(np->net))
					{
						op += mdns_append_AAAA_response(op, name, name_length, ttl, &(np->net->net_ipv6_gateway.my_ipv6_slaac_address));
						rcount += 1;
					}
#endif
					//unicast_response_ok &= (MDNS_UNICAST_RESPONSE_DESIRED_BIT & query_class);
				}
#endif
			}
		}

		if (DNS_RR_TYPE_PTR == query_type)
		{
			name_length = dns_uncompress_domain((const uint8_t *)dh, name_start, length, name);
			if (0 >= name_length) // We could not uncompress the name, so skip this question.
			{
				continue;
			}

			// HEXDUMP(name, name_length);
			if (mdns_check_our_address(np->net, name, name + name_length))
			{
				// PUTS("Answer PTR.\r\n");
				len = mdns_append_ptr_response_our_name(op, name, name_length, ttl);
				if (0 != len)
				{
					op += len;
					rcount += 1;
					//unicast_response_ok &= (MDNS_UNICAST_RESPONSE_DESIRED_BIT & query_class);
				}
			}

			if (dns_are_domains_equal(name, http_tcp_local_domain))
			{
				PUTS("_http._tcp.local\r\n");
				res = mdns_add_answers(np->net, MDNS_ADD_ANSWER_HTTP_TCP|MDNS_ADD_ANSWER_A|MDNS_ADD_ANSWER_AAAA, output, op - output, output_length, ttl, &rcount);
				if (0 > res)
				{
					PRINTF("%s res = %d\r\n",__FUNCTION__, res);
					return -1;
				}
				op += res;
			}

			if (dns_are_domains_equal(name, services_dns_sd_udp_local_domain))
			{
				PUTS("_services._dns-sd._udp.local\r\n");
				res = mdns_add_answers(np->net, MDNS_ADD_ANSWER_SERVICES, output, op - output, output_length, ttl, &rcount);
				if (0 > res)
				{
					PRINTF("%s res = %d\r\n",__FUNCTION__, res);
					return -1;
				}
				op += res;
			}

			if (dns_are_domains_equal(name, device_info_tcp_local_domain))
			{
				PUTS("_device-info._tcp.local\r\n");
				res = mdns_add_answers(np->net, MDNS_ADD_ANSWER_DEVICE_INFO|MDNS_ADD_ANSWER_A|MDNS_ADD_ANSWER_AAAA, output, op - output, output_length, ttl, &rcount);
				if (0 > res)
				{
					PRINTF("%s res = %d\r\n",__FUNCTION__, res);
					return -1;
				}
				op += res;
			}
		}
	}

	// Just ignore answers ("known answers") -- at least for now.
	(void)ancount; // Pacify the compiler.

	if (0 != rcount)
	{
		memset(oh, 0, sizeof(dns_header_t));
		oh->flags = htons((DNS_HEADER_QR | DNS_HEADER_AA));
		oh->ancount = htons(rcount);
		if (unicast_peer)
		{
			oh->id = dh->id;
		}
#if defined(MDNS_VERBOSE)
		PUTS("\r\nResponse:\r\n");
		HEXDUMP(output, op-output);
#endif
		// The default behavior when we return some output is to send it back to where the incoming packet came from.
		// If we want a multicast response we need to patch some addresses so that the response is sent from our IP/MAC address
		// to the appropriate multicast address instead.

#if defined(NETWORK_IPV6_SUPPORTED)
		if (np->is_ipv6 && (0 == unicast_peer))
		{
			// np->peer_ip = np->our_ip;	// This will cause the response to be sent to the same broadcast address that was used to reach us.
			np->peer_ip = ipv6_mdns_ll;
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
			if (0 == unicast_peer)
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
		return op - output;
	}

	return 0;
}

// Process an incoming mDNS response (i.e. an actual response to some query).
//
int ProcessMDnsResponse(network_packet_info_t *np, const dns_header_t *dh, int length, uint8_t *output, int output_length)
{
	uint16_t flags, ancount, dlen;
	const uint8_t *p;
	const uint8_t *end;
	uint8_t name[DNS_DOMAIN_BUFFER_SIZE];
	int name_start;
	int name_length;
	uint16_t query_type, query_class;
	int is_match;
	uint32_t ttl;
	int i;

	flags = ntohs(dh->flags);

	if (DNS_HEADER_QR != (flags & DNS_HEADER_QR))
	{
		// It is a query.
		return -1;
	}

	//qdcount = ntohs(dh->qdcount);
	ancount = ntohs(dh->ancount);

#if defined(MDNS_VERBOSE)
	PRINTF("%s() qdcount = %u ancount=%u\r\n", __FUNCTION__, qdcount, ancount);
	HEXDUMP(dh, length);
#endif

	p = (const uint8_t *)(dh + 1);
	end = ((const uint8_t *)(dh)) + length;

#if 0
	// In real mDNS qcount should be zero here.
	for (i = 0; i < qdcount; i++) // Just skip over queries.
	{
		p = dns_skip_name(p, end);
		p += 4;
	}
#endif

	for (i = 0; i < ancount; i++) // Process answers.
	{
		if (p > end)
		{
			return -1;
		}

		name_start = p - (const uint8_t *)dh;

		p = dns_skip_name(p, end);

		if ((p + 4) > end)
		{
			return -1;
		}

		query_type  = (256 * p[0]) + p[1];
		query_class = (256 * p[2]) + p[3];

#if defined(DNS_VERBOSE)
		PRINTF("%s: type = 0x%04x class = 0x%04x\r\n", __FUNCTION__, qtype, qclass);
#endif

		p += 4;

		if (p > (end - 5))
		{
			// We ran to the end of the packet.
			return -1;
		}

		ttl    = (0x1000000 * p[0]) + (0x10000 * p[1]) + (0x100 * p[2]) + p[3];
		dlen   = (256 * p[4]) + p[5];
		p += 6;

		if ((p + dlen) > end)
		{
			return 0;
		}

		if (DNS_QCLASS_IN != (MDNS_CLASS_MASK & query_class))
		{
			p += dlen;
			continue;
		}

		if ((DNS_RR_TYPE_A != query_type) || (DNS_RR_TYPE_A != query_type))
		{
			p += dlen;
			continue;
		}

		name_length = dns_uncompress_domain((const uint8_t *)dh, name_start, length, name);

		if (0 >= name_length) // We could not uncompress the name, so skip this response, it is probably not ours.
		{
			p += dlen;
			continue;
		}

		switch(query_type)
		{
#if defined(NETWORK_IPV4_SUPPORTED)
			case DNS_RR_TYPE_A:
				is_match = mdns_check_our_name(name);
				if (is_match)
				{
					if ((4 == dlen) && !is_ip4_address_ours(np->net, IP4_ADDRESS(p[0], p[1], p[2], p[3])))
					{
						PUTS("Received A record with our name but not our IPv4 address.\r\n");
						np->net->net_local_hostname_duplicate = 1;
					}
				}
				break;
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
			case DNS_RR_TYPE_AAAA:
				is_match = mdns_check_our_name(name);
				if ((is_match) && (16 == dlen))
				{
					if (!mdns_is_AAAA_ours(np->net, p))
					{
						PUTS("Received AAAA record with our name but not our IPv6 address.\r\n");
						np->net->net_local_hostname_duplicate = 1;
					}
				}
				break;
#endif

			default:
				break;
		}

		(void)ttl; // Just to pacify the compiler. We will use it later.
		(void)name_length;
		p += dlen;
	}

	return 0;
}

// Process mDNS messages as they come in.
//
int ProcessIncomingMulticastDnsMessage(network_packet_info_t *np, const dns_header_t *dh, int length, uint8_t *output, int output_length)
{
	uint16_t flags, qdcount, ancount;

	flags = ntohs(dh->flags);

	qdcount = ntohs(dh->qdcount);
	ancount = ntohs(dh->ancount);

	if (DNS_HEADER_QR == (flags & DNS_HEADER_QR))
	{
		// It is a response.
		if ((0 == qdcount) && (0 != ancount))
		{
			return ProcessMDnsResponse(np, dh, length, output, output_length);
		}

		return 0;
	}
	else
	{
		if (0 != qdcount)
		{
			if (mdns_ok_to_respond(np->net))
			{
				return ProcessMDnsQuery(np, dh, length, output, output_length);
			}
		}
	}

	return 0;
}
// ----------------------------------------------------------------------------------------------------------------------------------------
buffer_header_t *mdns_prepare_message(network_packet_info_t *np, network_interface_t *net, int is_ipv6)
{
	int res;
	buffer_header_t *mb;

	if (0 == np)
	{
		return 0;
	}

#if !defined(NETWORK_IPV4_SUPPORTED)
	if (!is_ipv6)
	{
		return 0;
	}
#endif

#if !defined(NETWORK_IPV6_SUPPORTED)
	if (is_ipv6)
	{
		return 0;
	}
#endif

	memset(np, 0, sizeof(network_packet_info_t));
	np->is_ipv6 = is_ipv6;

#if defined(NETWORK_IPV4_SUPPORTED)
	if (!is_ipv6)
	{
		SET_IPv4_Addr(np->peer_ip, MDNS_IPV4_ADDRESS);
	}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	if (is_ipv6)
	{
		np->peer_ip = ipv6_mdns_ll;
	}
#endif

	np->net = net;
	res = populate_network_info_details(np, ARP_RESPONSE_TIMEOUT_MS);

	if (0 != res)
	{
		return 0; // Failed to populate network details.
	}

	np->protocol = IP_PROTOCOL_UDP;
	np->our_port = NETWORK_MDNS_PORT;
	np->peer_port = NETWORK_MDNS_PORT;

	np->payload_offset += np->net->net_udp_header_size;

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return 0; // Could not grab a buffer.
	}

	mb->data = mb->buffer;
	mb->data_length = np->payload_offset;

	return mb;
}

int mdns_transmit_message(network_packet_info_t *np, buffer_header_t *mb)
{
	int res;
	add_all_headers_for_udp(mb->buffer, np, mb->data_length - np->payload_offset);
	// HEXDUMP(mb->buffer, mb->data_length);
	res = NetInterface_Transmit_Buffer(np, mb, ETHERNET_BUFFER_FULL_RETRIES);
	return res;
}
// ----------------------------------------------------------------------------------------------------------------------------------------
void mdns_append_our_name_to_buffer(buffer_header_t *mb)
{
	memcpy(&(mb->data[mb->data_length]), local_hostname, local_hostname[0] + 1);
	mb->data_length += local_hostname[0] + 1;
	memcpy(&(mb->data[mb->data_length]), dot_local_domain, sizeof(dot_local_domain));
	mb->data_length += sizeof(dot_local_domain);
}
// Build a DNS request to resolve our host name.
//
int build_mdns_probe_for_our_name(buffer_header_t *mb)
{
	dns_header_t *h;

	if (0 == mb)
	{
		return -1;
	}

	h = (dns_header_t *) &(mb->data[mb->data_length]);
	mb->data_length += sizeof(dns_header_t);
	memset(h, 0, sizeof(dns_header_t));
	h->id = htons(0);

	h->qdcount = htons(1);
	h->flags = htons(0);

	mdns_append_our_name_to_buffer(mb);

	if (0 >= Buffer_AppendChar(mb, (uint8_t)(DNS_RR_TYPE_ANY >> 8)))
	{
		return -1;
	}

	if (0 >= Buffer_AppendChar(mb, (uint8_t)DNS_RR_TYPE_ANY))
	{
		return -1;
	}

	if (0 >= Buffer_AppendChar(mb, (uint8_t)((DNS_QCLASS_IN) >> 8)))
	{
		return -1;
	}

	if (0 >= Buffer_AppendChar(mb, (uint8_t)(DNS_QCLASS_IN)))
	{
		return -1;
	}

	return 0;
}


int mdns_send_probe_for_our_name(network_interface_t *net)
{
	int res;
	int r4 = -1;
	int r6 = -1;
	buffer_header_t *mb;
	network_packet_info_t np;

#if defined(NETWORK_IPV4_SUPPORTED)
	mb = mdns_prepare_message(&np, net, 0);
	if (0 == mb)
	{
		return -1;
	}

	res = build_mdns_probe_for_our_name(mb);
	if (0 > res)
	{
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		return -1;
	}

	r4 = mdns_transmit_message(&np, mb);
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	mb = mdns_prepare_message(&np, net, 1);
	if (0 == mb)
	{
		return -1;
	}

	res = build_mdns_probe_for_our_name(mb);
	if (0 > res)
	{
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		return -1;
	}

	r6 = mdns_transmit_message(&np, mb);
#endif

	return ((0 <= r4) || (0 <= r6)) ? 0 : -1;
}
// ----------------------------------------------------------------------------------------------------------------------------------------
// Build a DNS announcement mapping our hostname to our IP addresses.
//
int build_mdns_announcement(buffer_header_t *mb, network_interface_t *net)
{
	dns_header_t *h;
	uint16_t rcount = 0;

	if ((0 == mb) || (0 == net))
	{
		return -1;
	}

	h = (dns_header_t *) &(mb->data[mb->data_length]);
	mb->data_length += sizeof(dns_header_t);
	memset(h, 0, sizeof(dns_header_t));
	h->id = htons(0);
	h->flags = htons((DNS_HEADER_QR | DNS_HEADER_AA));

#if defined(NETWORK_IPV4_SUPPORTED)
	if (NetInterface_IsIpv4Up(net))
	{
		mdns_append_our_name_to_buffer(mb);
		mb->data_length += mdns_append_A_response(&(mb->data[mb->data_length]), 0, 0, MDNS_TTL_SECONDS, net->net_my_ip_addr);
		rcount += 1;
	}

#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	if (NetInterface_HasIpv6LocalAddress(net))
	{
		mdns_append_our_name_to_buffer(mb);
		mb->data_length += mdns_append_AAAA_response(&(mb->data[mb->data_length]), 0, 0, MDNS_TTL_SECONDS, &(net->net_my_link_local_ip6_address));
		rcount += 1;
	}

#if !defined(IPV6_LINK_LOCAL_ONLY)
	if (NetInterface_HasIpv6SlaacAddress(net))
	{
		mdns_append_our_name_to_buffer(mb);
		mb->data_length += mdns_append_AAAA_response(&(mb->data[mb->data_length]), 0, 0, MDNS_TTL_SECONDS, &(net->net_ipv6_gateway.my_ipv6_slaac_address));
		rcount += 1;
	}
#endif
#endif

	h->ancount = htons(rcount);
	return (0 < rcount) ? 0 : -1;
}

int mdns_send_announcement(network_interface_t *net)
{
	int res;
	int r4 = -1;
	int r6 = -1;
	buffer_header_t *mb;
	network_packet_info_t np;

#if defined(NETWORK_IPV4_SUPPORTED)
	mb = mdns_prepare_message(&np, net, 0);
	if (0 == mb)
	{
		return -1;
	}

	res = build_mdns_announcement(mb, net);

	if (0 > res)
	{
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		return -1;
	}

	r4 = mdns_transmit_message(&np, mb);
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	mb = mdns_prepare_message(&np, net, 1);
	if (0 == mb)
	{
		return -1;
	}

	res = build_mdns_announcement(mb, net);

	if (0 > res)
	{
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		return -1;
	}

	r6 = mdns_transmit_message(&np, mb);
#endif

	return ((0 <= r4) || (0 <= r6)) ? 0 : -1;
}
// ----------------------------------------------------------------------------------------------------------------------------------------
void mdns_network_interface_down(network_interface_t *net)
{
	net->net_local_hostname_duplicate = 0;
	net->net_mdns_down_counter = 0;
	net->net_mds_probing_done = 0;
}

void mdns_network_interface_event(network_interface_t *net)
{
	net->net_mdns_down_counter = 3;
	net->net_mds_probing_done = 0;
}

void mdns_periodic(network_interface_t *net)
{
	if (0 == net->net_local_hostname_duplicate)
	{
		if (0 != net->net_mdns_down_counter)
		{
			if (net->net_mds_probing_done)
			{
				mdns_send_announcement(net);
				--(net->net_mdns_down_counter);
			}
			else
			{
				if (0 <= mdns_send_probe_for_our_name(net))
				{
					if (0 == --(net->net_mdns_down_counter))
					{
						net->net_mds_probing_done = 1;
						net->net_mdns_down_counter = 3;
					}
				}
			}
		}
	}
}
#endif

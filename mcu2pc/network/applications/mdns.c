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

// The mDNS support is experimental, I had no prior experience with it, but I thought some of its functions, such as being able
// to refer to a device by name instead of IP address was useful enough that even a partial implementation was justified.
//
// The device should spend properly formed mDNS responses to host name resolution queries.
// It normally sends responses as multicast, however if the source port of an incoming query is not the MDNS port it will just send the
// response unicast the the peer's IP address and port.
// Since it is only a simple mDNS implementation it can only send mDNS responses not 'normal' DNS responses, even though sending an mDNS
// response unicast is technically non-compliant, but some client software seems to work well with it, so I did not feel the need
// to complicate things and implement generating DNS (as opposed to mDNS) responses.
//
// The high bit in the class field that allows (but does not mandate) a unicast response is simply ignored for simplicity and the response
// is sent multicast. This is technically still compliant, and it is simpler than managing multiple response formats.
//
// The host name is properly probed for, if the probing fails (another node is using the same host name) we just back off.
// This behavior is OK for boot up / interface up time, but later on we should try to defend our name and only back off
// if the other side refuses to do so. This has NOT been implemented.
// If higher level code (business logic) sees that we have given up on the name it can choose another name and try probing again.
// Since it is more of a policy decision I have left it out of the mDNS code proper, which only provides mechanism how to do things,
// it does not make decisions regarding what to do.
//
// We use our host name as "service instance" name when responding to DNS-SD style queries, even though those could be different, but
// in this simple implementation that looked like unnecessary extra stuff that needs to be managed.
//
// No probing is performed for service instance names, this may be non-compliant, **TODO** Look into it later.
//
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
#include <api_error.h>
#include <managed_buffers.h>
#include <buffer_utilities.h>
#include <net_interface.h>
#include <network_routing.h>
#include <printing.h>

// #define MDNS_VERBOSE 1

#define MDNS_NUMBER_OF_PROBES 3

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

// Locks for the HOSTNAME list.
// We don't currently have a hostname cache, so the latter only locks the query list.
OS_SYS_Semaphore mdns_lock;

void lock_mDNS(void)
{
	OS_SYS_GETSEMAPHORE(mdns_lock, RTOS_TIMEOUT_FOREVER);
}

void unlock_mDNS(void)
{
	OS_SYS_POSTSEMAPHORE(mdns_lock);
}

// Set our local host name. DNS host names must be 63 characters or less.
// This function returns zero on success and a negative value on failure.
//
int mdns_set_our_hostname(const uint8_t *name, int name_length)
{
	int i;
	network_interface_t *net;

	if ((0 == name) || (0 >= name_length) || (63 < name_length))
	{
		return -1;
	}

	lock_mDNS();
		memcpy(local_hostname + 1, name, name_length);
		local_hostname[0] = name_length;
		for (i = 0; 0 != NetworkInterfaces[i]; i++)
		{
			net = NetworkInterfaces[i];
			if (NetIF_Ethernet == net->interface_type)
			{
				net->net_local_hostname_duplicate = 0;
				net->net_mdns_down_counter = MDNS_NUMBER_OF_PROBES;
				net->net_mds_probing_done = 0;
			}
		}
	unlock_mDNS();
	return 0;
}

// Retrieve our local host name and copy it to buffer.
// The buffer passed to this routine must have enough space to hold at least 63 characters.
// This function returns the number of characters copied.
//
int mdns_get_our_hostname(uint8_t *buffer)
{
	int res;
	lock_mDNS();
		res = local_hostname[0] & 0x3F;
		if (0 < res)
		{
			memcpy(buffer, local_hostname + 1, res);
		}
	unlock_mDNS();
	return res;
}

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

// This function can be called from network 'utility' functions as a simple way to check if a name is our host name.
// It returns non-zero if the name is ours and zero if they don't.
//
int mdns_is_name_ours(const char *name, int name_length)
{
	int res;
	uint8_t buffer[DNS_MAX_DOMAIN_NAME_LENGTH];
	res = dns_domain_name_to_labels(buffer, name, name + name_length);
	if (res > 0)
	{
		lock_mDNS();
			res = mdns_check_our_name(buffer);
		unlock_mDNS();
		return res;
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

int mdns_is_a_match(const uint8_t *service, const uint8_t *domain)
{
	if ((0 != local_hostname[0]) && dns_are_labels_equal(service, local_hostname)) // Sometimes the hostname is prepended to these queries.
	{
		service += local_hostname[0] + 1;
	}

	return dns_are_domains_equal(service, domain);
}
// ---------------------------------------------------------------------------------------------------------------------------------
#if defined(NETWORK_IPV4_SUPPORTED)
int mdns_append_A_response(uint8_t *output, const uint8_t *name, int name_length, uint32_t ttl, ip4_address_t address)
{
	uint8_t *op = output;
	if (0 != name_length)	// name_length==0 means the name has been appended already.
	{
		memcpy(op, name, name_length);
		op += name_length;
	}

	op += dns_append_response_header(op, DNS_RR_TYPE_A, (DNS_QCLASS_IN | MDNS_CASH_FLUSH), ttl, 4);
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

	op += dns_append_response_header(op, DNS_RR_TYPE_AAAA, (DNS_QCLASS_IN | MDNS_CASH_FLUSH), ttl, 16);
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
	op += dns_append_response_header(op, DNS_RR_TYPE_PTR, (DNS_QCLASS_IN | MDNS_CASH_FLUSH), ttl, data_length);
	memcpy(op, local_hostname, local_hostname[0] + 1);
	memcpy(op + local_hostname[0] + 1, dot_local_domain, sizeof(dot_local_domain));
	op += data_length;
	return op - output;
}

// --------------------------------------------------------------------------------------------------------------------
#define MDNS_ADD_ANSWER_A				0x00000001
#define MDNS_ADD_ANSWER_AAAA			0x00000002
#define MDNS_ADD_ANSWER_SERVICES		0x00000004
#define MDNS_ADD_ANSWER_HTTP_TCP		0x00000008
#define MDNS_ADD_ANSWER_DEVICE_INFO		0x00000010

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

		if ((length - ix) < (sizeof(device_info_tcp_local_domain) + DNS_ANSWER_HEADER_SIZE + data_length))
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
		if ((length - ix) < (2 + DNS_ANSWER_HEADER_SIZE + data_length))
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
		if ((length - ix) < (2 + DNS_ANSWER_HEADER_SIZE + data_length))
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
		data_length = sizeof(device_info_tcp_local_domain);
		if ((length - ix) < (sizeof(services_dns_sd_udp_local_domain) + DNS_ANSWER_HEADER_SIZE + data_length))
		{
			return -1;
		}
		tmp16 = dns_calculate_compressed_pointer(ix);
		memcpy(msg + ix, services_dns_sd_udp_local_domain, sizeof(services_dns_sd_udp_local_domain));
		ix += sizeof(services_dns_sd_udp_local_domain);
		ix += dns_append_response_header(msg + ix, DNS_RR_TYPE_PTR, DNS_QCLASS_IN, ttl, data_length);
		memcpy(msg + ix, device_info_tcp_local_domain, sizeof(device_info_tcp_local_domain));
		ix += sizeof(device_info_tcp_local_domain);
		*rcount += 1;	// Increment number of answers.

#if defined(CONFIG_INCLUDE_HTTPD)
		data_length = sizeof(http_tcp_local_domain);
		if ((length - ix) < (2 + DNS_ANSWER_HEADER_SIZE + data_length))
		{
			return -1;
		}
		msg[ix++] = (uint8_t)(tmp16 >> 8);
		msg[ix++] = (uint8_t)tmp16;
		ix += dns_append_response_header(msg + ix, DNS_RR_TYPE_PTR, DNS_QCLASS_IN, ttl, data_length);
		http_tcp_local_first_mention = dns_calculate_compressed_pointer(ix);
		memcpy(msg + ix, http_tcp_local_domain, sizeof(http_tcp_local_domain));
		ix += sizeof(http_tcp_local_domain);
		*rcount += 1;	// Increment number of answers.
#endif
	}
#if defined(CONFIG_INCLUDE_HTTPD)
	if (0 != (flags & MDNS_ADD_ANSWER_HTTP_TCP))
	{
		data_length =  local_hostname[0] + 1 + 2;
		if ((length - ix) < (sizeof(http_tcp_local_domain) +  + DNS_ANSWER_HEADER_SIZE + data_length))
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
		if ((length - ix) < (2 +  + DNS_ANSWER_HEADER_SIZE + data_length))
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
		if ((length - ix) < (2 +  + DNS_ANSWER_HEADER_SIZE + data_length))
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
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
	if ((0 != (flags & MDNS_ADD_ANSWER_A)) && NetInterface_IsIpv4Up(net))
	{
		res = mdns_append_our_name(msg, ix, length, &our_name_first_mention);
		if (0 > res)
		{
			return -1;
		}

		ix += res;

		if ((ix + (DNS_ANSWER_HEADER_SIZE + 4)) >= length)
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

			if ((ix + (DNS_ANSWER_HEADER_SIZE + 16)) >= length)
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

			if ((ix + (DNS_ANSWER_HEADER_SIZE + 16)) >= length)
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
	uint8_t name[MDNS_DOMAIN_BUFFER_SIZE];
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
	uint32_t standard_responses = 0;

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
			name_length = dns_uncompress_domain((const uint8_t *)dh, name_start, length, name, sizeof(name));
			if (0 >= name_length) // We could not uncompress the name, so skip this question.
			{
				continue;
			}

			is_match = mdns_check_our_name(name);

			if (is_match)
			{
				if (DNS_RR_TYPE_ANY == query_type)
				{
					standard_responses |= MDNS_ADD_ANSWER_A | MDNS_ADD_ANSWER_AAAA;
				}
				else if (DNS_RR_TYPE_A == query_type)
				{
					standard_responses |= MDNS_ADD_ANSWER_A;
				}
				else if (DNS_RR_TYPE_AAAA == query_type)
				{
					standard_responses |= MDNS_ADD_ANSWER_AAAA;
				}
			}
		}

		else if (DNS_RR_TYPE_PTR == query_type)
		{
			name_length = dns_uncompress_domain((const uint8_t *)dh, name_start, length, name, sizeof(name));
			if (0 >= name_length) // We could not uncompress the name, so skip this question.
			{
				continue;
			}

			if (mdns_check_our_address(np->net, name, name + name_length))
			{
				len = mdns_append_ptr_response_our_name(op, name, name_length, ttl);
				if (0 != len)
				{
					op += len;
					rcount += 1;
				}
			}

			else if (mdns_is_a_match(services_dns_sd_udp_local_domain, name))
			{
				standard_responses |= MDNS_ADD_ANSWER_SERVICES;
			}

			else if (mdns_is_a_match(http_tcp_local_domain, name))
			{
				standard_responses |= MDNS_ADD_ANSWER_HTTP_TCP|MDNS_ADD_ANSWER_A|MDNS_ADD_ANSWER_AAAA;
			}

			else if (mdns_is_a_match(device_info_tcp_local_domain, name))
			{
				standard_responses |= MDNS_ADD_ANSWER_DEVICE_INFO|MDNS_ADD_ANSWER_A|MDNS_ADD_ANSWER_AAAA;
			}
		}

		else if (DNS_RR_TYPE_SRV == query_type)
		{
			if (mdns_is_a_match(http_tcp_local_domain, name))
			{
				// PUTS("SRV: _http._tcp.local\r\n");
				standard_responses |= MDNS_ADD_ANSWER_HTTP_TCP|MDNS_ADD_ANSWER_A|MDNS_ADD_ANSWER_AAAA;
			}

			else if (mdns_is_a_match(device_info_tcp_local_domain, name))
			{
				// PUTS("SRV: _device-info._tcp.local\r\n");
				standard_responses |= MDNS_ADD_ANSWER_DEVICE_INFO|MDNS_ADD_ANSWER_A|MDNS_ADD_ANSWER_AAAA;
			}
		}
	}

	res = mdns_add_answers(np->net, standard_responses, output, op - output, output_length, ttl, &rcount);
	if (0 > res)
	{
		PRINTF("%s res = %d\r\n",__FUNCTION__, res);
		return -1;
	}
	op += res;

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

void mdns_save_address_from_response(const uint8_t *name, const ip_address_t *ip,  uint32_t ttl, uint16_t query_type)
{
	int i;

	for (i = 0; i < (NETWORK_DNS_MAX_OUTSTANDING_REQUEST); i++)
	{
		dns_lock_host_list();
			if (0xffff == dns_outstanding_hostname_queries[i].id)
			{
				if (query_type == dns_outstanding_hostname_queries[i].query_type)
				{
					if (dns_are_domains_equal(name, dns_outstanding_hostname_queries[i].domain_name))
					{
						dns_outstanding_hostname_queries[i].ip = *ip;
						dns_outstanding_hostname_queries[i].lifetime = ttl;
						dns_outstanding_hostname_queries[i].life_start = OS_SYS_GET_TIME_TICKS();
						OS_SYS_POSTSEMAPHORE(dns_query_event[i]);
					}
				}
			}
		dns_unlock_host_list();
	}
}

// Process an incoming mDNS response (i.e. an actual response to some query).
//
int ProcessMDnsResponse(network_packet_info_t *np, const dns_header_t *dh, int length, uint8_t *output, int output_length)
{
	uint16_t flags, ancount, dlen;
	const uint8_t *p;
	const uint8_t *end;
	uint8_t name[MDNS_DOMAIN_BUFFER_SIZE];
	int name_start;
	int name_length;
	uint16_t query_type, query_class;
	int is_match;
	uint32_t ttl;
	uint32_t tmp;
	ip_address_t ip_addr;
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

		if ((DNS_RR_TYPE_AAAA != query_type) && (DNS_RR_TYPE_A != query_type))
		{
			p += dlen;
			continue;
		}

		name_length = dns_uncompress_domain((const uint8_t *)dh, name_start, length, name, sizeof(name));

		if (0 >= name_length) // We could not uncompress the name, so skip this response, it is probably not ours.
		{
			p += dlen;
			continue;
		}

		switch(query_type)
		{
#if defined(NETWORK_IPV4_SUPPORTED)
			case DNS_RR_TYPE_A:
				if (4 == dlen)
				{
					tmp = IP4_ADDRESS(p[0], p[1], p[2], p[3]);
					is_match = mdns_check_our_name(name);
					if (is_match)
					{
						if (!is_ip4_address_ours(np->net, tmp))
						{
							PUTS("Received A record with our name but not our IPv4 address.\r\n");
							np->net->net_local_hostname_duplicate = 1;
						}
					}
					else
					{
						SET_IPv4_Addr(ip_addr, tmp);
						mdns_save_address_from_response(name, &ip_addr,  ttl, query_type);
					}
				}
				break;
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
			case DNS_RR_TYPE_AAAA:
				if (16 == dlen)
				{
					memcpy(&ip_addr, p, sizeof(ip_address_t));
					is_match = mdns_check_our_name(name);
					if (is_match)
					{
						if (!is_ip6_address_ours(np->net, &ip_addr))
						{
							PUTS("Received AAAA record with our name but not our IPv6 address.\r\n");
							np->net->net_local_hostname_duplicate = 1;
						}
					}
					else
					{
						mdns_save_address_from_response(name, &ip_addr,  ttl, query_type);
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
	int res;
	uint16_t flags, qdcount, ancount;

	flags = ntohs(dh->flags);

	qdcount = ntohs(dh->qdcount);
	ancount = ntohs(dh->ancount);

	if (DNS_HEADER_QR == (flags & DNS_HEADER_QR))
	{
		// It is a response.
		if ((0 == qdcount) && (0 != ancount))
		{
			lock_mDNS();
				res = ProcessMDnsResponse(np, dh, length, output, output_length);
			unlock_mDNS();
			return res;
		}

		return 0;
	}
	else
	{
		if (0 != qdcount)
		{
			res = 0;
			lock_mDNS();
				if (mdns_ok_to_respond(np->net))
				{
					res = ProcessMDnsQuery(np, dh, length, output, output_length);
				}
			unlock_mDNS();
			return res;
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

	h->qdcount = htons(2);
	h->flags = htons(0);

	mdns_append_our_name_to_buffer(mb);

	if (0 >= Buffer_AppendChar(mb, (uint8_t)(DNS_RR_TYPE_A >> 8)))
	{
		return -1;
	}

	if (0 >= Buffer_AppendChar(mb, (uint8_t)DNS_RR_TYPE_A))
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

	mdns_append_our_name_to_buffer(mb);

	if (0 >= Buffer_AppendChar(mb, (uint8_t)(DNS_RR_TYPE_AAAA >> 8)))
	{
		return -1;
	}

	if (0 >= Buffer_AppendChar(mb, (uint8_t)DNS_RR_TYPE_AAAA))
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
// Build a query to resolve a host name and send it.
//
int send_mdns_hostname_resolution_request_to_interface(network_interface_t *net, uint16_t query_type, const uint8_t *dns_domain_name, int name_length)
{
	buffer_header_t *mb;
	int res;
	int r4 = -1;
	int r6 = -1;
	network_packet_info_t np;

	if ((0 == dns_domain_name) || (0 >= name_length))
	{
		return -1;
	}

#if defined(NETWORK_IPV4_SUPPORTED)
	mb = mdns_prepare_message(&np, net, 0);
	if (0 == mb)
	{
		return -1;
	}

	res = build_dns_hostname_resolution_request(mb, 0, query_type, dns_domain_name, name_length);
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

	res = build_dns_hostname_resolution_request(mb, 0, query_type, dns_domain_name, name_length);
	if (0 > res)
	{
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		return -1;
	}

	r6 = mdns_transmit_message(&np, mb);
#endif

	return ((0 <= r4) || (0 <= r6)) ? 0 : -1;
}

int send_mdns_hostname_resolution_request(uint16_t query_type, const uint8_t *dns_domain_name, int name_length)
{
	network_interface_t *net;
	int i;
	int results = 0;

#if defined(NETWORK_ETHERNET_SUPPORTED)
	// Currently we only do mDNS on Ethernet.
	for (i = 0; 0 != NetworkInterfaces[i]; i++)
	{
		net = NetworkInterfaces[i];
		if (NetIF_Ethernet == net->interface_type)
		{
			results |= (0 <= send_mdns_hostname_resolution_request_to_interface(net, query_type, dns_domain_name, name_length));
		}
	}
	return results ? 0 : -1;
#else
	return -1;
#endif
}

// Build and send a DNS query message using the previous function, but also record the query in the list of outstanding queries
// so that the host name and some parameters can be filled in when a response comes back.
//
int mdns_query_host_address(int ipv6_addr, const char *hostname, size_t hostname_length)
{
	uint16_t query_type;
	int i;
	int res, len;

	if (0 == hostname)
	{
		return API_EFAULT;
	}

	if (0 == hostname_length)
	{
		return API_EINVAL;
	}

	if ((DNS_MAX_DOMAIN_NAME_LENGTH) <= hostname_length) // We do need an extra byte when encode a name as labels as opposed to dotted, hence the <=.
	{
		return API_ENAMETOOLONG;
	}

	if (0 == ipv6_addr)
	{
#if defined(NETWORK_IPV4_SUPPORTED)
		query_type = DNS_RR_TYPE_A;
#else
		return API_EAFNOSUPPORT;
#endif
	}
	else
	{
#if defined(NETWORK_IPV6_SUPPORTED)
		query_type = DNS_RR_TYPE_AAAA;
#else
		return API_EAFNOSUPPORT;
#endif
	}

	res = API_EBUSY;

	dns_lock_host_list();
		for (i = 0; i < (NETWORK_DNS_MAX_OUTSTANDING_REQUEST); i++)
		{
			if (0 == dns_outstanding_hostname_queries[i].id)
			{
				memset(&(dns_outstanding_hostname_queries[i]), 0, sizeof(dns_hostname_query_record_t));
				dns_outstanding_hostname_queries[i].id = 0xFFFF;
				len = dns_domain_name_to_labels(dns_outstanding_hostname_queries[i].domain_name, hostname, hostname + hostname_length);
				if (0 >= len) // This should never happen.
				{
					res = len;
					continue;
				}
				// dns_outstanding_hostname_queries[i].life_start = 0;
				// dns_outstanding_hostname_queries[i].lifetime = 0;
				// memset(&(dns_outstanding_hostname_queries[i].ip), 0, sizeof(ip_address_t));
				dns_outstanding_hostname_queries[i].query_type = query_type;
				OS_SYS_RESETSEMAPHORE(dns_query_event[i]);
				res = send_mdns_hostname_resolution_request(query_type, dns_outstanding_hostname_queries[i].domain_name, len);
				if (0 == res)
				{
					res = i;
				}
				break;
			}
		}
	dns_unlock_host_list();

	return res;
}

// Retrieve the host's IP address from mDNS.
// User specifies whether to retrieve an IPv4 or IPv6 address.
//
int mdns_retrieve_host_IPvX_address(ip_address_t *host_ip, int ipv6_addr, const char *hostname, size_t hostname_length, uint32_t query_timeout_ms)
{
	int res;
	res = mdns_query_host_address(ipv6_addr, hostname, hostname_length);

	if (0 <= res)
	{
		res = dns_retrieve_query_result(res, host_ip, query_timeout_ms);
	}

	return res;
}
// Try to retrieve the IP address of a HOSTNAME.local host from mDNS.
// The caller should check if the name actually ends in .local (this function will try to retrieve any name in
// case some hosts are answering to something other than the default .local domain).
// A negative return value indicates failure.
//
int mdns_retrieve_host_address(ip_address_t *host_ip, const char *hostname, size_t hostname_length, uint32_t query_timeout_ms)
{
	int res = -1;

#if defined(NETWORK_IPV6_SUPPORTED)
	res = mdns_retrieve_host_IPvX_address(host_ip, 1, hostname, hostname_length, query_timeout_ms);
	if (0 <= res)	// If we have successfully retrieved an IPv6 address that is it, just return success.
	{
		return res;
	}
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
	res = mdns_retrieve_host_IPvX_address(host_ip, 0, hostname, hostname_length, query_timeout_ms);
#endif

	return res;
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
	lock_mDNS();
		net->net_local_hostname_duplicate = 0;
		net->net_mdns_down_counter = 0;
		net->net_mds_probing_done = 0;
	unlock_mDNS();
}

void mdns_network_interface_event(network_interface_t *net)
{
	lock_mDNS();
		net->net_mdns_down_counter = MDNS_NUMBER_OF_PROBES;
		net->net_mds_probing_done = 0;
	unlock_mDNS();
}

void mdns_periodic(network_interface_t *net)
{
	lock_mDNS();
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
							net->net_mdns_down_counter = MDNS_NUMBER_OF_PROBES;
						}
					}
				}
			}
		}
	unlock_mDNS();
}

int mdns_init(void)
{
	OS_SYS_CREATESEMAPHORE(mdns_lock, 1);
#if !defined(NETWORK_DNS_SUPPORT)
	return dns_host_data_init();
#else
	return 0;
#endif
}
#endif

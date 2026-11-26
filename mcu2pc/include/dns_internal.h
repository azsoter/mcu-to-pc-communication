/*
* dns_internal.h
*
*  Created on: Sep 12, 2024
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2024-2026.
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
#ifndef DNS_INTERNAL_H_
#define DNS_INTERNAL_H_
#ifdef __cplusplus
extern "C" {
#endif

#include <network_config.h>

#if defined(NETWORK_DNS_SUPPORT)
#include <network.h>
#include <os_sys.h>

struct dns_server_entry
{
	ip_address_t ip;				// The IP address of the DNS server.
	const network_interface_t *net; // DNS server is only accessible through this interface.
	OS_SYS_Time	life_start;			// The start time when the entry was recorded.
	uint32_t lifetime;				// Lifetime in seconds.
	uint32_t owner;					// Which interface added the name serves (and therefore owns it). A bitmap.
};
typedef struct dns_server_entry dns_server_entry_t;

extern int retrieve_dns_server_by_index(int ix, dns_server_entry_t *entry);
extern void dns_remove_dependents(const network_interface_t *net, int is_ipv6);

#define DNS_SERVER_OWNER_STATIC		0x80000000	// DNS server entry is 'static' it wasn't dynamically configured though any interface.

#define DNS_MAX_DOMAIN_NAME_LENGTH 255	// The maximum length of a series of labels forming a domain name in a DNS query or response.

struct dns_hostname_query_record
{
	uint16_t id;	// The ID of the query packet.
	uint8_t domain_name[DNS_MAX_DOMAIN_NAME_LENGTH + 1];
	ip_address_t ip;
	OS_SYS_Time	life_start;			// The start time when the entry was recorded.
	uint32_t lifetime;				// Lifetime in seconds.
	uint16_t query_type;			// The type of query we want an answer for.
};
typedef struct dns_hostname_query_record dns_hostname_query_record_t;

#endif

#if defined(NETWORK_MDNS_SUPPORT) || defined(NETWORK_DNS_SUPPORT)
// https://datatracker.ietf.org/doc/html/rfc883
//
struct dns_header
{
	uint16_t id;		// ID.
	uint16_t flags; 	// Various flags or flag-like objects.
	uint16_t qdcount; 	// Question count.
	uint16_t ancount;	// Answer count.
	uint16_t nscount;	// Name server count in the authority records.
	uint16_t rscount;	// Addition resource record count.
};
typedef struct dns_header dns_header_t;

#define DNS_HEADER_QR			0x8000	// Query or response (Set means response).
#define DNS_HEADER_OPCODE_MASK	0x7800	// Opcode.
#define DNS_HEADER_AA			0x0400	// Authoritative answer.
#define DNS_HEADER_TC			0x0200	// Truncation. (1: Message has been truncated.)
#define DNS_HEADER_RD			0x0100  // Recursion Desired.
#define DNS_HEADER_RA			0x0080	// Recursion available.
#define DNS_HEADER_Z			0x0070	// Reserved
#define DNS_HEADER_RCODE_MASK	0x000f	// Response code.

#define DNS_OPCODE_STANDARD_QUERY	0x0000	// Standard Query
#define DNS_OPCODE_INVERSE_QUERY	0x0800	// Inverse Query
#define DNS_OPCODE_STATUS_REQUEST	0x1000	// Server status request.

#define DNS_RCODE_NO_ERROR			 0		// No error.
#define DNS_RCODE_FORMAT_ERROR		 1		// Format error.
#define DNS_RCODE_SERVER_FAILURE	 2		// Server failure.
#define DNS_RCODE_NAME_ERROR		 3		// Name Error.
#define DNS_RCODE_NOT_IMPLEMENTED	 4		// Not Implemented -- Query type not supported.
#define DNS_RCODE_REFUSED			 5		// Refused (server refused the opration for policy reasons).

// https://datatracker.ietf.org/doc/html/rfc1035
#define DNS_RR_TYPE_A		 1	// Host Address
#define DNS_RR_TYPE_NS		 2	// An authoritative name server
#define DNS_RR_TYPE_MD		 3	// Mail destination
#define DNS_RR_TYPE_MF		 4	// Mail forwarder
#define DNS_RR_TYPE_CNAME	 5	// CNAME
#define DNS_RR_TYPE_SOA		 6	// Start of a zone of authority
#define DNS_RR_TYPE_WKS		11	// Well-known service
#define DNS_RR_TYPE_PTR		12	// Domain name pointer.
#define DNS_RR_TYPE_MX		15	// Mail exchange
#define DNS_RR_TYPE_TXT		16	// Text string
#define DNS_RR_TYPE_SRV		33	// Service record.
#define DNS_RR_TYPE_AAAA	28	// Host Address (IPv6) https://datatracker.ietf.org/doc/html/rfc3596

#define DNS_RR_TYPE_ANY	   255	// In queries it means request all records.

#define DNS_QCLASS_IN		0x0001	// IN -- Internet.
#define DNS_QCLASS_ANY		0x00ff

#define DNS_COMPRESSED_NAME_POINTER_BITS_MASK 0xC0 // In the length byte it indicates that the field is a pointer.

#define DNS_ANSWER_HEADER_SIZE 10

extern OS_SYS_Semaphore dns_query_event[NETWORK_DNS_MAX_OUTSTANDING_REQUEST];
extern dns_hostname_query_record_t dns_outstanding_hostname_queries[NETWORK_DNS_MAX_OUTSTANDING_REQUEST];
extern void dns_lock_host_list(void);
extern void dns_unlock_host_list(void);
extern int dns_host_data_init(void);

extern const uint8_t *dns_skip_name(const uint8_t *p, const uint8_t *end);
extern int dns_uncompress_domain(const uint8_t *msg, int ix, int length, uint8_t *buffer, int buffer_length);
extern int dns_are_labels_equal(const uint8_t *label1, const uint8_t *label2);
extern int dns_are_domains_equal(const uint8_t *d1, const uint8_t *d2);
extern int dns_label_to_number(const uint8_t *p);
extern int dns_label_to_hex_digit(const uint8_t *p);
extern int dns_append_response_header(uint8_t *p, uint16_t rr_type, uint16_t rr_class, uint32_t ttl, uint16_t data_length);
extern int dns_domain_name_to_labels(uint8_t *p, const char *host_name, const char *end);
extern int build_dns_hostname_resolution_request(buffer_header_t *mb, uint16_t id, uint16_t query_type, const uint8_t *dns_domain_name, int name_length);
extern int dns_retrieve_query_result(int ix, ip_address_t *host_ip, uint32_t query_timeout_ms);

#endif

// To save stack space just use 128, domain names can be up to 255 bytes, but we are not going to deal with anything that long.
#define MDNS_DOMAIN_BUFFER_SIZE 128

#if defined(NETWORK_MDNS_SUPPORT)
#define NETWORK_MDNS_PORT 5353

#define MDNS_UNICAST_RESPONSE_DESIRED_BIT 0x8000
#define MDNS_CASH_FLUSH 0x8000
#define MDNS_CLASS_MASK 0x7FFF

extern int ProcessIncomingMulticastDnsMessage(network_packet_info_t *np, const dns_header_t *dh, int length, uint8_t *output, int output_length);
extern void mdns_network_interface_down(network_interface_t *net);
extern void mdns_network_interface_event(network_interface_t *net);
extern void mdns_periodic(network_interface_t *net);
#endif

#if defined(NETWORK_DNS_SUPPORT)
extern uint16_t dns_client_port;
extern int ProcessIncomingDNSResponse(network_packet_info_t *np, const dns_header_t *dh, int length, uint8_t *output, int output_length);
extern int dns_test(void);
#endif

#ifdef __cplusplus
}
#endif

#endif // DNS_INTERNAL_H_

/*
* ipv6.h
*
*  Created on: Jan 28, 2021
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

#ifndef IPV6_H_
#define IPV6_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <network_config.h>

#define IP6_HEADER_VERSION_MASK			0xF0000000
#define IP6_HEADER_VERSION_SHIFT		28
#define IP6_HEADER_TRAFFIC_CLASS_MASK 	0x0FF00000
#define IP6_HEADER_TRAFFIC_CLASS_SHIFT	20
#define IP6_HEADER_FLOW_LABEL_MASK		0x000FFFFF
#define IP6_HEADER_FLOW_LABEL_SHIFT		0

PACKED_STRUCTURE(struct ip6_header
{
	uint32_t version_traffic_class_and_flow_label;
	uint16_t payload_length;
	uint8_t  next_header;
	uint8_t  hop_limit;
	ip6_address_t source_ip;
	ip6_address_t destination_ip;
});
typedef struct ip6_header ip6_header_t;

PACKED_STRUCTURE(struct ip6_options_header
{
	uint8_t		next_header;
	uint8_t		header_extension_length;
	uint8_t		options_and_padding[6];
});

typedef struct ip6_options_header ip6_options_header_t;

#define IPv6_PROTOCOL_ICMP 0x3A

// These go to the same field (next header) as protocol codes.
#define IPv6_HEADER_HOP_BY_HOP_OPTIONS	0x00
#define IPv6_HEADER_FRAGMENT 			0x2C
#define IPv6_HEADER_DESTINATION_OPTIONS	0x3C

// Auto configuration.
// From https://tools.ietf.org/html/rfc4861:
#define IPV6_RETRANS_TIMER_MS 1000
#define IPV6_MAX_UNICAST_SOLICIT 3
#define IPV6_MAX_MULTICAST_SOLICIT 3
#define MAX_NEIGHBOR_ADVERTISEMENT 3


#if defined(NETWORK_IPV6_SUPPORTED)
extern const uint8_t solicited_node_multicast_prefix[13];
extern const ip6_address_t ipv6_all_nodes_ll;
extern const ip6_address_t ipv6_all_routers_ll;
extern const ip6_address_t ipv6_mld_v2_reports;
#if defined(NETWORK_MDNS_SUPPORT)
extern const ip6_address_t ipv6_mdns_ll;
#endif
extern int process_ipv6(network_packet_info_t *np, ip6_header_t *header, int length, uint8_t *output, int output_length);
extern int create_ip6_header_with_parameters(const network_packet_info_t *np, ip6_header_t *oh, int payload_length, uint8_t hop_limit);
extern int create_ip6_header(const network_packet_info_t *np, ip6_header_t *oh, int payload_length);
extern int ip6address_equal(const ip6_address_t *addr1, const ip6_address_t *addr2);

extern char *format_ip6_address(const ip6_address_t *ipaddr, char *buffer);
extern void print_ip6_address(const ip6_address_t *ipaddr, const char *name);
extern void print_ipv6_prefix(const ip6_address_t *ipaddr, unsigned int length, const char *name);
extern void print_ip6_header(ip6_header_t *header);

extern void ipv6_fill_multicast_mac_address(const ip6_address_t *multicast_ip, uint8_t *mac);
extern void make_solicited_mode_multicast_address(ip6_address_t *solicited_node_multicast_address, const ip6_address_t *ipaddress);
extern void lock_ipv6_router_config(void);
extern void unlock_ipv6_router_config(void);
extern void ipv6_router_reset(ipv6_router_information_t *router);
extern int is_ip6_address_ours(const network_interface_t *net, const ip6_address_t *address);
extern int ipv6_init(void);
extern int ipv6_init_interface(network_interface_t *net);
extern void adjust_ipv6_sender_address(network_packet_info_t *np);

#if defined(NETWORK_ETHERNET_SUPPORTED)
extern int ipv6_check_multicast_mac(const network_interface_t *net, const ethernet_mac_address_t *mac);
#endif

#if defined(NETWORK_SOFTWARE_CHECKSUMS)

extern uint16_t calculate_udp_checksum_ipv6(ip6_header_t *ih, udp_header_t *udp);

#if defined(NETWORK_TCP_SUPPORTED)
uint16_t calculate_tcp_checksum_ipv6(ip6_header_t *ih, tcp_segment_header_t *tcph);
#endif // defined(NETWORK_TCP_SUPPORTED)

#endif // defined(NETWORK_SOFTWARE_CHECKSUMS)

#endif // defined(NETWORK_IPV6_SUPPORTED)

#ifdef __cplusplus
}
#endif

#endif /* IPV6_H_ */

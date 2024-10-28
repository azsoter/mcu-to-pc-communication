/*
* icmpv6.h
*
*  Created on: Aug 18, 2023
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2023-2024.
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

#ifndef ICMPV6_H_
#define ICMPV6_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <network_config.h>

#if defined(NETWORK_IPV6_SUPPORTED)

#include <network.h>
#include <ipv6.h>
#include <ipv6_routing.h>

#define ICMPv6_TYPE_DESTINATION_UNREACHABLE				  1

#define		ICMPv6_CODE_NO_ROUTE_TO_DESTINATION			  0
#define		ICMPv6_CODE_COMMUNICATION_PROHIBITED		  1
#define		ICMPv6_CODE_BEYOND_SCOPE_OF_SOURCE_ADDRESS	  2
#define		ICMPv6_CODE_ADDRESS_UNREACHABLE			      3
#define		ICMPv6_CODE_PORT_UNREACHABLE				  4
#define		ICMPv6_CODE_SORCE_ADDRESS_FAILED_INGRESS_POLICY 5
#define		ICMPv6_CODE_REJECT_ROUTE_TO_DESTINATION		  6

#define ICMPv6_TYPE_PARAMETER_PROBLEM				  	  1
#define		ICMPv6_CODE_ERRONEOUS_HEADER_FIELD			  0
#define		ICMPv6_CODE_UNRECOGNIZED_NEXT_HEADER		  1
#define		ICMPv6_CODE_UNRECODNIZED_IPV6_OPTION		  2

#define ICMPv6_TYPE_ECHO_REQUEST           				128
#define ICMPv6_TYPE_ECHO_REPLY             				129
#define ICMPv6_TYPE_MLD_QUERY							130
#define ICMPv6_TYPE_MLD_REPORT							131
#define ICMPv6_TYPE_MLD_DONE							132
#define ICMPv6_TYPE_ROUTER_SOLICITATION   				133
#define ICMPv6_TYPE_ROUTER_ADVERTISEMENT   				134
#define ICMPv6_TYPE_NEIGHBOR_SOLICITATION  				135
#define ICMPv6_TYPE_NEIGHBOR_ADVERTISEMENT 				136
#define ICMPv6_NEIGHBOR_ADVERTISEMENT_FLAG_ROUTER	    0x80000000
#define ICMPv6_NEIGHBOR_ADVERTISEMENT_FLAG_SOLICITED	0x40000000
#define ICMPv6_NEIGHBOR_ADVERTISEMENT_FLAG_OVERRIDE  	0x20000000

#define ICMPv6_OPTION_PREFIX_INFORMATION_ON_LINK_FLAG							0x80
#define ICMPv6_OPTION_PREFIX_INFORMATION_AUTONOMOUS_ADDRESS_CONFIGURATION_FLAG	0x40

#define ICMPv6_TYPE_MLDv2 								143
#define MLDv2_RECORD_TYPE_MODE_IS_INCLUDE	1
#define MLDv2_RECORD_TYPE_MODE_IS_EXCLUDE	2
#define MLDv2_RECORD_TYPE_CHANGE_TO_INCLUDE_MODE 3
#define MLDv2_RECORD_TYPE_CHANGE_TO_EXCLUDE_MODE 4

#define ICMPv6_NDP_OPTION_TYPE_SOURCE_LINK_LAYER_ADDRESS	1
#define ICMPv6_NDP_OPTION_TYPE_TARGET_LINK_LAYER_ADDRESS	2
#define ICMPv6_NDP_OPTION_TYPE_PREFIX_INFORMATION			3
#define ICMPv6_NDP_OPTION_TYPE_REDIRECT_HEADER				4
#define ICMPv6_NDP_OPTION_TYPE_MTU							5

#define ICMPv6_NDP_OPTION_TYPE_RDNSS					   25 // https://datatracker.ietf.org/doc/html/rfc8106
// --------------------------------------------------------------------------------------------------------------
PACKED_STRUCTURE(struct icmpv6_pseudo_header
{
	ip6_address_t source_ip;
	ip6_address_t destination_ip;
	uint32_t icmpv6_length;
	uint8_t padding[3];
	uint8_t next_header;
});
typedef struct icmpv6_pseudo_header icmpv6_pseudo_header_t;

typedef struct icmp_header icmpv6_header_t;
// --------------------------------------------------------------------------------------------------------------

PACKED_STRUCTURE(struct icmpv6_option
{
	uint8_t  type;
	uint8_t  length;
	uint16_t reserved;
});

typedef struct icmpv6_option icmpv6_option_t;

PACKED_STRUCTURE(struct icmpv6_option_prefix_information
{
	uint8_t  type;
	uint8_t  length;
	uint8_t  prefix_length;
	uint8_t  flags;
	uint32_t valid_lifetme;
	uint32_t preferred_lifetime;
	uint32_t reserved;
	ip6_address_t  prefix;
});
typedef struct icmpv6_option_prefix_information icmpv6_option_prefix_information_t;

PACKED_STRUCTURE(struct icmpv6_option_mtu
{
	uint8_t  type;
	uint8_t  length;
	uint16_t reserved;
	uint32_t mtu;
});
typedef struct icmpv6_option_mtu icmpv6_option_mtu_t;

PACKED_STRUCTURE(struct icmpv6_option_rdnss
{
	uint8_t  type;
	uint8_t  length;
	uint16_t reserved;
	uint32_t lifetime;
	ip6_address_t rdnss[1];
});
typedef struct icmpv6_option_rdnss icmpv6_option_rdnss_t;


PACKED_STRUCTURE(struct icmpv6_router_advertisement
{
	uint8_t  type;
	uint8_t  code;
	uint16_t checksum;
	uint8_t  cur_hop_limit;
	uint8_t  autoconfig_flags;
	uint16_t router_lifetime;
	uint32_t reachable_time;
	uint32_t retransmission_timer;
	icmpv6_option_t options[1];
});
typedef struct icmpv6_router_advertisement icmpv6_router_advertisement_t;

/*
PACKED_STRUCTURE(struct icmpv6_option_prefix_information
{
	uint8_t  type;
	uint8_t  length;
});
*/

PACKED_STRUCTURE(struct icmpv6_option_link_layer_address_eth
{
	uint8_t  type;
	uint8_t  length;
	uint8_t  mac_address[6];
});

typedef struct icmpv6_option_link_layer_address_eth icmpv6_option_link_layer_address_eth_t;

PACKED_STRUCTURE(struct icmpv6_neighbor_advertisement
{
	uint8_t  type;
	uint8_t  code;
	uint16_t checksum;
	uint32_t flags;
	ip6_address_t  target_address;
	icmpv6_option_t options[1];
});
typedef struct icmpv6_neighbor_advertisement icmpv6_neighbor_advertisement_t;

PACKED_STRUCTURE(struct icmpv6_neighbor_solicitation
{
	uint8_t  type;
	uint8_t  code;
	uint16_t checksum;
	uint32_t reserved;
	ip6_address_t  target_address;
	icmpv6_option_t options[1];
});
typedef struct icmpv6_neighbor_solicitation icmpv6_neighbor_solicitation_t;

PACKED_STRUCTURE(struct icmpv6_router_solicitation
{
	uint8_t  type;
	uint8_t  code;
	uint16_t checksum;
	uint32_t reserved;
	icmpv6_option_t options[1];
});
typedef struct icmpv6_router_solicitation icmpv6_router_solicitation_t;

PACKED_STRUCTURE(struct icmpv6_mld
{
	uint8_t  type;
	uint8_t  code;
	uint16_t checksum;
	uint16_t maximum_response_delay;
	uint16_t reserved;
	ip6_address_t  multicast_address;
});

typedef struct icmpv6_mld icmpv6_mld_t;

PACKED_STRUCTURE(struct icmpv6_mldv2_multicasst_address_record
{
	uint8_t 		record_type;
	uint8_t			aux_data_length;
	uint16_t		num_of_sources;
	ip6_address_t	multicast_address;
	ip6_address_t   sources[];
});
typedef struct icmpv6_mldv2_multicasst_address_record icmpv6_mldv2_multicasst_address_record_t;

PACKED_STRUCTURE(struct icmpv6_mld_v2
{
	uint8_t  type;
	uint8_t  code;
	uint16_t checksum;
	uint16_t reserved;
	uint16_t num_of_records;
	icmpv6_mldv2_multicasst_address_record_t records[];
});
typedef struct icmpv6_mld_v2 icmpv6_mld_v2_t;

PACKED_STRUCTURE(struct icmpv6_echo
{
	uint8_t  type;
	uint8_t  code;
	uint16_t checksum;
	uint16_t identifier;
	uint16_t sequence_number;
});
typedef struct icmpv6_echo icmpv6_echo_t;

#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
extern uint16_t calculate_icmpv6_checksum(network_packet_info_t *np, icmpv6_header_t *header, int length);
extern void set_icmpv6_checksum(network_packet_info_t *np, icmpv6_header_t *header, int length);
#endif

extern int send_icmpv6_mld_report(network_interface_t *net, int version);
extern int icmpv6_send_echo_request(network_interface_t *net, const ip_address_t *peer);
extern int send_ipv6_request_for_hw_address(network_interface_t *net, const ip_address_t *sender_ip, const ip6_address_t *ip);
extern int send_ipv6_dad_probe(network_interface_t *net, const ip6_address_t *ip_to_probe_for);
extern int send_icmpv6_router_solicitation(network_interface_t *net);
extern int announce_our_ipv6_address(network_interface_t *net, int use_slaac_address);
extern int process_icmpv6(network_packet_info_t *np, icmpv6_header_t *header, int length, uint8_t hop_limit, uint8_t *output, int output_length);
#endif /* NETWORK_IPV6_SUPPORTED */

#ifdef __cplusplus
}
#endif

#endif /* ICMPV6_H_ */

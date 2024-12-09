/*
* network.h
*
*  Created on: Oct 10, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2024.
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

#ifndef NETWORK_H_
#define NETWORK_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <network_config.h>
#include <managed_buffers.h>
#include <os_sys.h>
#include <in.h>

// ----------- Debugging support ---------------
#define NETWORK_VERBOSE
#if defined(NETWORK_VERBOSE)
#define NETWORK_VERBOSE_ETHERNET	0x01
#define NETWORK_VERBOSE_IP4			0x02
#define NETWORK_VERBOSE_ICMP		0x04
#define NETWORK_VERBOSE_UDP			0x08
#define NETWORK_VERBOSE_ARP			0x10
#define NETWORK_VERBOSE_IP6			0x20
#define NETWORK_VERBOSE_ICMPv6		0x40
#define NETWORK_VERBOSE_CHECKSUM	0x80

#define NETWORK_VERBOSE_TCP					0x7F00 // All of TCP
#define NETWORK_VERBOSE_TCP_STATE			0x0100
#define NETWORK_VERBOSE_TCP_RESET			0x0200
#define NETWORK_VERBOSE_TCP_INPUT			0x0400
#define NETWORK_VERBOSE_TCP_OUTPUT			0x0800
#define NETWORK_VERBOSE_TCP_TRAFFIC			0x1000
#define NETWORK_VERBOSE_TCP_INTERACTION		0x2000
#define NETWORK_VERBOSE_TCP_RETRANSMISSION	0x4000

#define NETWORK_VERBOSE_DATAGRAM	0x00200000
#define NETWORK_VERBOSE_DHCP		0x00400000
#define NETWORK_VERBOSE_ROUTING		0x00800000

#define NETWORK_VERBOSE_PPP			0x01000000
#define NETWORK_VERBOSE_PPP_ERROR	0x02000000
#define NETWORK_VERBOSE_PPP_LCP		0x04000000
#define NETWORK_VERBOSE_PPP_AUTH	0x08000000
#define NETWORK_VERBOSE_PPP_IPV6	0x20000000
#define NETWORK_VERBOSE_PPP_IPV4	0x40000000

#define NETWORK_VERBOSE_ERROR		0x80000000

extern uint32_t network_verbose;
#endif
// ---------------------------------------------
#define IP4_ADDRESS(B1, B2, B3, B4) ((0x1000000UL * (B1)) + (0x10000UL * (B2)) + (0x100UL * (B3)) + B4)

#define ETHERTYPE_IP 	0x0800
#define ETHERTYPE_ARP	0x0806
#define ETHERTYPE_IPV6 	0x86DD

#define ETHERNET_MAC_ADDRESS_LENGTH 6

//
#define ETHERNET_RESULT_OK			 0
#define ETHERNET_RESULT_FAILED		-1
#define ETHERNET_RESULT_NO_BUFFER 	-2

#define NETWORK_ERROR_FAILED		-1
#define NETWORK_ERROR_WOULDBLOCK	-2
#define NETWORK_ERROR_PORT_NOT_OPEN -4

PACKED_STRUCTURE(struct ethernet_header
{
	uint8_t destination_mac[ETHERNET_MAC_ADDRESS_LENGTH];
	uint8_t source_mac[ETHERNET_MAC_ADDRESS_LENGTH];
	uint16_t ethertype;
});
typedef struct ethernet_header ethernet_header_t;

// https://en.wikipedia.org/wiki/Address_Resolution_Protocol
#define ETH_ARP_OPER_REQUEST 1
#define ETH_ARP_OPER_REPLY   2

PACKED_STRUCTURE(struct etharp_header
{
	uint16_t	htype;	// Hardware type.
	uint16_t	ptype;	// Protocol type;
	uint8_t		hlen;	// Hardware address length.
  	uint8_t		plen;	// Protocol address length.
  	uint16_t	oper;	// Operation.
  	uint8_t		sha[6];	// Sender hardware address.
  	uint32_t	spa;	// Sender Protocol Address.
  	uint8_t		tha[6];	// Target hardware address.
  	uint32_t	tpa;	// Target Protocol Address.

});
typedef struct etharp_header etharp_header_t;

// https://en.wikipedia.org/wiki/IPv4

#define IP4_HEADER_VERSION_MASK		0xF0
#define IP4_HEADER_VERSION_SHIFT	4
#define IP4_HEADER_IHL_MASK			0x0F
#define IP4_HEADER_IHL_SHIFT		0

#define IP4_FLAGS_RESERVED 			0x8000
#define IP4_FLAGS_DONT_FRAGMENT 	0x4000
#define IP4_FLAGS_MORE_FRAGMENTS 	0x2000

#define IP4_HEADER_FLAGS_MASK			0xE000
#define IP4_HEADER_SEGMENT_OFFSET_MASK	0x1FFF

#define IP4_PROTOCOL_ICMP 1
#define IP_PROTOCOL_TCP  6
#define IP_PROTOCOL_UDP 17

PACKED_STRUCTURE(struct ip4_header
{
	uint8_t version_and_ihl;
	uint8_t dscp_ecn;
	uint16_t total_length;
	uint16_t identification;
	uint16_t flags;
	uint8_t  ttl; // Time to live.
	uint8_t  protocol;
	uint16_t header_checksum;
	uint32_t source_ip;
	uint32_t destination_ip;
});
typedef struct ip4_header ip4_header_t;

PACKED_STRUCTURE(struct udp_header
{
	uint16_t source_port;
	uint16_t destination_port;
	uint16_t length;
	uint16_t checksum;
});
typedef struct udp_header udp_header_t;

PACKED_STRUCTURE(struct icmp_header
{
	uint8_t type;
	uint8_t code;
	uint16_t checksum;
	uint32_t some_stuff;
});
typedef struct icmp_header icmp_header_t;

PACKED_STRUCTURE(struct icmp_echo
{
	uint8_t  type;
	uint8_t  code;
	uint16_t checksum;
	uint16_t identifier;
	uint16_t sequence_number;
});
typedef struct icmp_echo icmp_echo_t;

// https://en.wikipedia.org/wiki/Transmission_Control_Protocol
PACKED_STRUCTURE(struct tcp_segment_header
{
	uint16_t source_port;
	uint16_t destination_port;
	uint32_t sequence_number;
	uint32_t acknowledgement_number;
	uint16_t flags;
	uint16_t window_size;
	uint16_t checksum;
	uint16_t urgent_pointer;
});

typedef struct tcp_segment_header tcp_segment_header_t;

// --------------------------------------------------------
struct ethernet_mac_address
{
	uint8_t bytes[ETHERNET_MAC_ADDRESS_LENGTH];
};
typedef struct ethernet_mac_address ethernet_mac_address_t;

#if defined(NETWORK_IPV6_SUPPORTED)
struct ipv6_router_information
{
#if !defined(IPV6_LINK_LOCAL_ONLY)
	ip6_address_t router_ip_address;
	ip6_address_t my_ipv6_slaac_address; // IPv6 address set by SLAAC based on the advertisement of this router.
	ip6_address_t prefix;
	OS_SYS_Time timestamp; // Time stamp of the last refresh.
	uint16_t router_lifetime; // In seconds.
	uint8_t prefix_length;
	int8_t	prefix_on_link;
	uint8_t solicitations_sent_since_last_advertisement;
	int8_t	is_valid;
	int8_t	is_stale;
	int8_t	ipv6_slaac_address_is_duplicate;
	int8_t	ipv6_slaac_address_is_set;
	int8_t	ipv6_slaac_address_ready;
#endif
	uint8_t			cur_hop_limit;
	volatile int8_t	state_changed;	// There was a state change in the internal machinery.
	uint32_t		mtu;
};
typedef struct ipv6_router_information ipv6_router_information_t;
#endif

#define NET_OFFLOAD_CHECKSUM_IPV4		0x01
// #define NET_OFFLOAD_CHECKSUM_IPV6		0x02 /* This does not actually exist. */
#define NET_OFFLOAD_CHECKSUM_ICMPV4		0x04
#define NET_OFFLOAD_CHECKSUM_ICMPV6		0x08
#define NET_OFFLOAD_CHECKSUM_UDP_IPV4	0x10
#define NET_OFFLOAD_CHECKSUM_UDP_IPV6	0x20
#define NET_OFFLOAD_CHECKSUM_TCP_IPV4	0x40
#define NET_OFFLOAD_CHECKSUM_TCP_IPV6	0x80

enum network_interface_type
{
	NetIF_Undefined = 0,
	NetIF_Local		= 1,
	NetIF_Ethernet	= 2,
	NetIF_PPP		= 3
};

#if defined(NETWORK_IPV4_SUPPORTED) && defined(NETWORK_IPV4_DHCP_SUPPORTED) && defined(NETWORK_ETHERNET_SUPPORTED)
typedef struct dhcp_info dhcp_info_t;
#endif

struct network_interface
{
	char					net_name[8];	// Human readable name for the interface (for debugging prints, etc.)
	void					*device;		// The device that is used for communication, such as an Ethernet device or a PPP connection.
#if defined(NETWORK_ETHERNET_SUPPORTED)
	ethernet_mac_address_t  net_my_hw_addr;
#endif
	uint16_t				net_mtu;
#if defined(NETWORK_IPV4_SUPPORTED)
	ip4_address_t			net_my_ip_addr;
	ip4_address_t			net_netmask;
	ip4_address_t			net_gateway;
#if defined(NETWORK_ETHERNET_SUPPORTED) && !defined(USE_STATIC_IP)
	ip4_address_t			arp_reply_ip_address;
	ethernet_mac_address_t	arp_reply_mac_address;
	OS_SYS_Time				last_arp_request_time;
#if defined(NETWORK_IPV4_DHCP_SUPPORTED)
	OS_SYS_Time				dhcp_last_state_transition_time;
	uint32_t				dhcp_xid;
	dhcp_info_t				*DHCP_Info;
	uint8_t					dhcp_state;
#endif
#endif
#endif
#if defined(NETWORK_IPV6_SUPPORTED)
	ipv6_router_information_t 	net_ipv6_gateway;
	ip6_address_t			  	net_my_link_local_ip6_address;
#endif
	uint16_t				net_hw_header_size;		// For calculating offsets in buffers.
	uint16_t				net_ip4_header_size;	// For calculating offsets in buffers, number should include options.
#if defined(NETWORK_IPV6_SUPPORTED)
	uint16_t				net_ip6_header_size;	// For calculating offsets in buffers, number should include options.
#endif
	uint16_t				net_udp_header_size;	// For calculating offsets in buffers, this always seems to be sizeof(udp_header_t).
#if defined(NETWORK_IPV6_SUPPORTED)
	OS_SYS_Time 			ipv6_last_transmit;		// Time of the last transmit during negotiation with routers, etc.
	uint8_t					net_ipv6_retransmit_count;
	volatile int8_t			net_ipv6_mld_request;
	int8_t					net_ipv6_link_local_address_is_duplicate;
	int8_t					net_ipv6_link_local_address_ready;
	int8_t					net_is_ipv6_ready;			// True after Link Local address has been confirmed.
	int8_t					net_is_ipv6_initialized;	// True after setting Link local address, etc. when we can process packets.
#endif
	int8_t					net_is_link_up;			// Cable is plugged in.
	int8_t					net_is_configured;		// IP address, etc. has been configured.
	int8_t					net_is_ready;			// Ready to use.
	uint8_t					net_offload_checksum;	// Bitmap of what checksums are done in hardware.
	enum network_interface_type interface_type;
#if defined(NETWORK_MDNS_SUPPORT)
	uint8_t					net_local_hostname_duplicate;	// mDNS thinks our local name is already in use, disable mDNS services.
	uint8_t					net_mdns_down_counter;			// Remaining mDNS probes / announcements that need to be sent.
	uint8_t					net_mds_probing_done;			// mDNS probing has finished.
#endif
};
typedef struct network_interface network_interface_t;
// --------------------------------------------------------
struct network_packet_info
{
	uint8_t *buffer;				// The actual address of the data packet being processed.
	int16_t length;					// The length of the data inside the buffer.
	int16_t payload_offset;			// The offset of the "payload" (may change depending on which layer is being processed).
	buffer_header_t *incoming_mb;	// If the data is in a managed buffer its header MAY be passed around here, the callee may consume the buffer (to avoid copying data).
#if defined(NETWORK_ETHERNET_SUPPORTED)
	// MAC fields.
	ethernet_mac_address_t peer_mac;
	ethernet_mac_address_t our_mac;
#endif
	uint16_t type; // Ethertype -- we may use it to mean packet type even if it is not ethernet.
	// These only apply to internet packets.
	ip_address_t peer_ip;
	ip_address_t our_ip;
	uint16_t peer_port;
	uint16_t our_port;
	uint8_t protocol;				// TCP, UDP, ICMP, etc.
	uint8_t is_ipv6:1;
	uint8_t is_unicast:1;
	uint8_t is_looped:1;
	network_interface_t *net;
};
typedef struct network_packet_info network_packet_info_t;

extern int is_ip_address_ipv6(const ip_address_t *ipaddr);
extern int is_ip_address_ipv6_link_local(const ip_address_t *ipaddr);
extern char *format_ip_address(const ip_address_t *ipaddr, char *buffer);

#if defined(NETWORK_IPV6_SUPPORTED)
#define FORMATTED_IP_ADDRESS_BUFFER_SIZE 40
extern uint16_t network_MDDS6(network_interface_t *net);
#define IPv4_Addr(IP6) ntohl((IP6).dwords[3])

// Store an IPv4 address inside an IPv6 data structure.
// There is a little cheating, we want the undefined (all zeroes) entry to look always the same.
// So if the IPv4 address passed to this macro is 0 we always set dword[2] to zero even
// if IPv4-mapped IPv6 is used (in which case it would contain 0xFFFF in the word just before the IPv4 address.
// This is cheating, but the goal is to have only one representation of undefined IP address / IP_ADDRESS_ZERO.
//
#define SET_IPv4_Addr(IP6, IP4) do { \
									(IP6).dwords[0]= IPV4_INSIDE_IPV6_0;  \
									(IP6).dwords[1]= IPV4_INSIDE_IPV6_1; \
									(IP6).dwords[2]= (0 == (IP4)) ? 0 : IPV4_INSIDE_IPV6_2; \
									(IP6).dwords[3]= htonl((IP4)); \
									} while(0)

#define print_ip_address(IP6, NAME) print_any_ip_address(&(IP6), NAME)
#define IP_EQ(IP6_0, IP6_1) ip6address_equal(&(IP6_0), &(IP6_1))
extern const ip6_address_t ipv6_all_zeroes;
#define IP_ADDRESS_ZERO ipv6_all_zeroes
#else
#define FORMATTED_IP_ADDRESS_BUFFER_SIZE 16
#define IPv4_Addr(IP4) (IP4)
#define SET_IPv4_Addr(IP4_D, IP4) (IP4_D) = (IP4)
#define print_ip_address(IP4, NAME) print_ip4_address(IP4, NAME)
#define IP_EQ(IP4_0, IP4_1) ((IP4_0) == (IP4_1))
#define IP_ADDRESS_ZERO 0
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
extern uint16_t network_MDDS4(network_interface_t *net);
#endif

extern uint16_t network_MDDS(network_packet_info_t *np);
// --------------------------------------------------------
struct network_statistics
{
	uint32_t ethernet_tx;
	uint32_t ethernet_rx;
	uint32_t ppp_tx;
	uint32_t ppp_rx;
	uint32_t tcp_rx;
	uint32_t tcp_tx;
	uint32_t datagram_tx;
	uint32_t datagram_rx;
};

#define DUMMY_IP4_ADDRESS 0xFFFFFFFF
#define MDNS_IPV4_ADDRESS 0xE00000FB
// --------------------------------------------------------
#if defined(NETWORK_IPV6_SUPPORTED)
extern void ipv6_periodic(network_interface_t *net);
#endif

// --------------------------------------------------------
extern struct network_statistics NetStats;

extern network_interface_t LoopBackInterface;

#if defined(NETWORK_SOFTWARE_CHECKSUMS)
extern uint16_t in_checksum(uint8_t *addr, uint16_t count);
extern uint16_t in_checksum_acc(uint16_t acc, uint8_t *addr, uint16_t count);

#endif

#if defined(NETWORK_SOFTWARE_ICMP_CHECKSUM)
extern void set_icmp_checksum(icmp_header_t *header, int length);
#endif

extern void print_all_low_level_headers(const network_interface_t *net, uint8_t *p);

extern void print_mac_address(const uint8_t *mac, const char *name);
extern void print_any_ip_address(const ip_address_t *ipaddr, const char *name);
extern int is_loopback_address(const ip_address_t *ip);
extern int create_udp_header(const network_packet_info_t *np, struct udp_header *oh, uint16_t length);
extern int add_ip_and_hardware_headers(uint8_t *buffer, network_packet_info_t *np, uint16_t length);
extern int add_all_headers_for_udp(uint8_t *buffer, network_packet_info_t *np, uint16_t length);

#if defined(NETWORK_IPV4_SUPPORTED) && defined(NETWORK_ETHERNET_SUPPORTED)
extern int send_arp_request(network_interface_t *net, uint32_t target_ip, uint32_t source_ip);
extern int check_arp_probe_conflict(const network_interface_t *net, ip4_address_t addr);
extern int arp_init(void);
#endif

// This function must be defined in the application code, to handle any 'raw' UDP traffic (mot using the socket interface).
extern int process_udp_datagram(network_packet_info_t *np, uint8_t *input, int length, uint8_t *output, int output_length);

// Utility functions to allocate buffer for a UDP datagram, set its parameters and prepend the headers.
// The datagram is created in a managed buffer.
extern buffer_header_t *get_buffer_for_udp_datagram(network_packet_info_t *np, OS_SYS_Time timeout);
extern void create_basic_udp_datagram_packet_info(network_packet_info_t *np, network_interface_t *net, int is_ipv6);
extern int  add_headers_to_udp_datagram(network_packet_info_t *np, buffer_header_t *mb);

// The loopback interface for testing.
extern void LoopBackInterfaceInit(void);
extern int LoopbackTransmitBuffer(buffer_header_t *mb, int is_ipv6, unsigned int retries);
extern int LoopbackTransmitData(const uint8_t *data, uint16_t length, int is_ipv6, unsigned int retries);
extern int LoopbackReceiver(OS_SYS_Time timeout);
extern void LoopbackReceiverLoop(void *p);

extern int NetworkInit(void);

#if defined(NETWORK_IPV4_SUPPORTED)
#include <ipv4.h>
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
#include <ipv6.h>
#endif

#ifdef __cplusplus
}
#endif

#endif /* NETWORK_H_ */

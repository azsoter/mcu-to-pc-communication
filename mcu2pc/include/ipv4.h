/*
* ipv4.h
*
*  Created on: Feb 10, 2021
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

#ifndef IPV4_H_
#define IPV4_H_

#ifdef __cplusplus
extern "C" {
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
extern char *format_ip4_address(ip4_address_t ipaddr, char *buffer);
extern void print_ip4_address(ip4_address_t ipaddr, const char *name);
extern void print_ip4_header(struct ip4_header *header);
extern int create_ip4_header(const network_packet_info_t *np, struct ip4_header *oh, uint16_t total_length);
extern int process_arp(network_packet_info_t *np, struct etharp_header *header, int length, uint8_t *output, int output_length);
extern int process_ipv4(network_packet_info_t *np, struct ip4_header *header, int length, uint8_t *output, int output_length);
extern void print_arp_packet(struct etharp_header *header);
extern int is_ip4_address_ours(const network_interface_t *net, ip4_address_t address);
extern int ipv4_init(void);
extern int ipv4_init_interface(network_interface_t *net);

#define ICMP_TYPE_ECHO_REQUEST 8
#define ICMP_TYPE_ECHO_REPLY 0
#define ICMP_TYPE_DESTINATION_UNREACHABLE 3

#define ICMP_CODE_DESTINATION_PORT_UNREACHABLE 3
#define ICMP_CODE_DESTINATION_PROTOCOL_UNREACHABLE 2

#if defined(NETWORK_SOFTWARE_CHECKSUMS)
extern uint16_t calculate_udp_checksum_ipv4(ip4_header_t *ih, udp_header_t *udp);

#if defined(NETWORK_TCP_SUPPORTED)
extern uint16_t calculate_tcp_checksum_ipv4(ip4_header_t *ih, tcp_segment_header_t *tcph);
#endif // defined(NETWORK_TCP_SUPPORTED)

#endif // defined(NETWORK_SOFTWARE_CHECKSUMS)

#if defined(NETWORK_ETHERNET_SUPPORTED)
extern int ipv4_check_multicast_mac(const network_interface_t *net, const ethernet_mac_address_t *mac);
#endif

#endif // defined(NETWORK_IPV4_SUPPORTED)

#ifdef __cplusplus
}
#endif

#endif /* IPV4_H_ */

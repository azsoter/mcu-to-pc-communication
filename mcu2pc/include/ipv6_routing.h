/*
 * ipv6_routing.h
 *
 *  Created on: Aug 1, 2023
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2024. All rights reserved.
 */

#ifndef IPV6_ROUTING_H_
#define IPV6_ROUTING_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <network_config.h>

#if defined(NETWORK_IPV6_SUPPORTED)

#include <network.h>
extern int ipv6_routing_init(void);
extern const ip_address_t *ipv6_choose_our_address(network_interface_t *net, const ip_address_t *peer_ip);

#if defined(NETWORK_ETHERNET_SUPPORTED)
extern void ipv6_add_or_update_neighbor_information(ip6_address_t *ip_address, const ethernet_mac_address_t *mac, int router, int update_only);
extern int get_destination_ethernet_address_ipv6(const ip_address_t *ip_address, ethernet_mac_address_t *mac);
extern int conditionally_send_ipv6_request_hw_address(network_interface_t *net, const ip_address_t *ip, ethernet_mac_address_t *src_mac);
extern int fill_in_destination_hardware_address_ipv6(network_packet_info_t *np, uint32_t timeout_ms);
extern void print_ipv6_address_cache(int skip_invalid);
#endif // NETWORK_ETHERNET_SUPPORTED

#endif // NETWORK_IPV6_SUPPORTED

#ifdef __cplusplus
}
#endif

#endif /* IPV6_ROUTING_H_ */

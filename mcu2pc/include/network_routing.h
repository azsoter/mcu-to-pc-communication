/*
 * network_routing.h
 *
 *  Created on: Nov 5, 2023
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2023. All rights reserved.
 */

#ifndef NETWORK_ROUTING_H_
#define NETWORK_ROUTING_H_
#ifdef __cplusplus
extern "C" {
#endif

#include <network.h>

extern network_interface_t *network_get_suitable_interface(const ip_address_t *my_address, const ip_address_t *remote_address, int is_ipv6);
extern int populate_network_info_details(network_packet_info_t *np, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif
#endif /* NETWORK_ROUTING_H_ */

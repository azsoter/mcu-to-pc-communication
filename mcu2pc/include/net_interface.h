/*
 * net_interface.h
 *
 *  Created on: Oct 19, 2023
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2023. All rights reserved.
 */

#ifndef NET_INTERFACE_H_
#define NET_INTERFACE_H_
#ifdef __cplusplus
extern "C" {
#endif

#include <network.h>

extern int NetInterface_Transmit_DataPacket(const network_packet_info_t *np, uint8_t *data, uint16_t length, unsigned int retries);
extern int NetInterface_Transmit_Buffer(const network_packet_info_t *np, buffer_header_t *mb, unsigned int retries);

extern int NetInterface_IsUp(network_interface_t *net);

#if defined(NETWORK_IPV4_SUPPORTED)
extern int NetInterface_IsIpv4Up(network_interface_t *net);
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
extern int NetInterface_HasIpv6LocalAddress(network_interface_t *net);
extern int NetInterface_HasIpv6Router(network_interface_t *net);
extern int NetInterface_HasIpv6SlaacAddress(network_interface_t *net);
#endif

extern network_interface_t *NetworkInterfaces[];

#ifdef __cplusplus
}
#endif

#endif /* NET_INTERFACE_H_ */

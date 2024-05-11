/*
 * arp_tables.h
 *
 *  Created on: Dec 1, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
 */

#ifndef ARP_TABLES_H_
#define ARP_TABLES_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <network.h>

#if defined(NETWORK_ETHERNET_SUPPORTED)
extern int get_destination_ethernet_address(ip4_address_t ipaddress, ethernet_mac_address_t *mac);
extern void add_arp_table_entry_ipv4(ip4_address_t ip4address, const ethernet_mac_address_t *mac);
extern int arp_request_hardware_address(const network_interface_t *net, uint32_t target_ip, uint32_t source_ip);
extern int fill_in_destination_hardware_address(network_packet_info_t *np, uint32_t timeout_ms);
extern int arp_tables_init(void);
#endif // NETWORK_ETHERNET_SUPPORTED

#ifdef __cplusplus
}
#endif

#endif /* ARP_TABLES_H_ */

/*
* arp_tables.h
*
*  Created on: Dec 1, 2020
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2020-2025.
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

#ifndef ARP_TABLES_H_
#define ARP_TABLES_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <network.h>

#if defined(NETWORK_ETHERNET_SUPPORTED)
extern int get_destination_ethernet_address(ip4_address_t ipaddress, ethernet_mac_address_t *mac);
extern void add_arp_table_entry_ipv4(ip4_address_t ip4address, const ethernet_mac_address_t *mac);
extern int arp_request_hardware_address(network_interface_t *net, uint32_t target_ip, uint32_t source_ip);
extern int fill_in_destination_hardware_address(network_packet_info_t *np, uint32_t timeout_ms);
extern int arp_tables_init(void);
#endif // NETWORK_ETHERNET_SUPPORTED

#ifdef __cplusplus
}
#endif

#endif /* ARP_TABLES_H_ */

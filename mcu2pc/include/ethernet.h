/*
 * ethernet.h
 *
 *  Created on: Feb 5, 2021
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
 */

#ifndef ETHERNET_H_
#define ETHERNET_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <network_config.h>
#if defined(NETWORK_ETHERNET_SUPPORTED)

extern int create_ethernet_header(const network_interface_t *net, void *header, uint16_t ether_type, const ethernet_mac_address_t *peer_mac, int is_broadcast);
extern void print_ethernet_header(void *header);
extern int ethernet_process_packet(network_interface_t *net, uint8_t *buffer, int length, uint8_t *output_buffer, int output_buffer_length);
extern void ethernet_process_incoming(network_interface_t *net, uint8_t *buffer, int length, uint8_t *output_buffer, int output_buffer_length);

// Transmit an Ethernet packet.
// Most Ethernet drivers have the notion of having a limited number of buffers, this function 'hands over' the data
// to the HW transmitter (usually DMA) by placing it to those buffers.
// The retry parameter specifies how hard we should try this if buffers are full.
// If there is no spare buffer we can retry a few times and sleep one tick in between so that there is a chance for some buffers to free up.
// Normally do not want to do this indefinitely, networks can, after all, loose packets later on anyway, so upper layers should be
// able to handle  packet loss.
// If we can't transmit something over Ethernet for several milliseconds it probably indicates that there is something
// more serious going on anyway, cables can be unplugged, the system overloaded, or some other reason preventing packet transmission
// that is not immediately obvious at the point where we are just trying to send a packet, so essentially timing out is reasonable.
//
extern int ethernet_transmit_data_packet_with_retries(const network_interface_t *net, uint8_t *data, uint16_t length, unsigned int retries);
extern int Ethernet_Transmit_DataPacket(const network_interface_t *net, uint8_t *data, uint16_t length, uint32_t timeout_ms);

// Transmit an Ethernet packet that sits in a managed buffer.
// The retries parameter is as described at ethernet_transmit_data_packet_with_retries().
// Either this function or ethernet_transmit_data_packet_with_retries() can be the 'lower level' one, i.e. if the transmitter uses managed buffers
// to queue up packets to transmit this function may just add the packet to that queue.
// In that case it may make sense to have ethernet_transmit_data_packet_with_retries() implemented as a wrapper around
// ethernet_transmit_buffer_with_retries().
// But if the data needs to be copied to some fixed transmit buffer (e.g. because of DMA, etc.) it may make sense to do it the other way.
// From the application point of view the managed buffer is gone (released) regardless if the operation was successful.
//
extern int ethernet_transmit_buffer_with_retries(const network_interface_t *net, buffer_header_t *mb, unsigned int retries);
extern int Ethernet_Transmit_Buffer(const network_interface_t *net, buffer_header_t *mb, uint32_t timeout_ms);

extern int ethernet_hardware_init(network_interface_t *net);
extern network_interface_t *ethernet_init(void);
extern void ethernet_periodic(void);
#endif // defined(NETWORK_ETHERNET_SUPPORTED)

#ifdef __cplusplus
}
#endif

#endif /* ETHERNET_H_ */

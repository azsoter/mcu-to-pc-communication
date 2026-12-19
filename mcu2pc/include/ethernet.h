/*
* ethernet.h
*
*  Created on: Feb 5, 2021
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2021-2026.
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
extern void ethernet_receiver_thread(void *p);
extern uint32_t ethernet_rx_buffer_count(const network_interface_t *net);

#if defined(CONFIG_ETHERNET_TRANSMITTER_THREAD)
extern void ethernet_transmitter_thread(void *p);
extern int ethernet_enqueue_user_xmit_buffer(const network_interface_t *net, buffer_header_t *mb, uint32_t timeout_ms);
#endif

// Transmit an Ethernet packet.
// Most Ethernet drivers have the notion of having a limited number of buffers, this function 'hands over' the data
// to the HW transmitter (usually DMA) by placing it to those buffers.
// The timeout_ms parameter specifies how long we should wait if buffers are full.
// If there is no spare buffer we can retry a few times and sleep one tick in between so that there is a chance for some buffers to free up.
// Normally do not want to do this indefinitely, networks can, after all, loose packets later on anyway, so upper layers should be
// able to handle  packet loss.
// If we can't transmit something over Ethernet for several milliseconds it probably indicates that there is something
// more serious going on anyway, cables can be unplugged, the system overloaded, or some other reason preventing packet transmission
// that is not immediately obvious at the point where we are just trying to send a packet, so essentially timing out is reasonable.
//
extern int ethernet_transmit_datapacket(const network_interface_t *net, uint8_t *data, uint16_t length, uint32_t timeout_ms);
#define Ethernet_Transmit_DataPacket(NET, DATA, LENGTH, TO_MS) ethernet_transmit_datapacket(NET, DATA, LENGTH, TO_MS)
//extern int Ethernet_Transmit_DataPacket(const network_interface_t *net, uint8_t *data, uint16_t length, uint32_t timeout_ms);

// Transmit an Ethernet packet that sits in a managed buffer.
// The timeout parameter is as described above.
// Either this function or Ethernet_Transmit_DataPacket can be the 'lower level' one, i.e. if the transmitter uses managed buffers
// to queue up packets to transmit this function may just add the packet to that queue.
// In that case it may make sense to have Ethernet_Transmit_DataPacket() implemented as a wrapper around
// Ethernet_Transmit_Buffer().
// But if the data needs to be copied to some fixed transmit buffer (e.g. because of DMA, etc.) it may make sense to do it the other way.
// From the application point of view the managed buffer is gone (released) regardless if the operation was successful.
//
extern int ethernet_transmit_buffer(const network_interface_t *net, buffer_header_t *mb, uint32_t timeout_ms);

#if defined(CONFIG_ETHERNET_TRANSMITTER_THREAD)
#define Ethernet_Transmit_Buffer(NET, MB, TO_MS) ethernet_enqueue_user_xmit_buffer(NET, MB, TO_MS)
#else
#define Ethernet_Transmit_Buffer(NET, MB, TO_MS) ethernet_transmit_buffer(NET, MB, TO_MS)
#endif

#if defined(NETWORK_PROTOCOLS_USE_HW_TX_BUFFERS)
// Get a hardware transmit buffer for an Ethernet device.
// The idea is that higher level protocols can build packets directly in the transmit buffer so as to avoid unnecessary copying.
// Implementation must be provided by the target specific code for the supported devices.
extern buffer_header_t *ethernet_get_transmit_buffer(network_interface_t *net, OS_SYS_Time timeout_ticks);
#define Ethernet_Get_Transmit_Buffer(NET, TIMEOUT) ethernet_get_transmit_buffer(NET, TIMEOUT)

// Release a hardware transmit buffer on the Ethernet device.
// It is included for completeness but normally Ethernet_TransmitBuffer() releases the buffer so this function is usually
// not called from higher level code.
// Implementation must be provided by the target specific code for the supported devices.
extern int ethernet_release_transmit_buffer(network_interface_t *net, buffer_header_t *mb, OS_SYS_Time timeout_ticks);
#define Ethernet_Release_Transmit_Buffer(NET, MB, TIMEOUT) ethernet_release_transmit_buffer(NET, MB, TIMEOUT)
#endif

extern int ethernet_hardware_init(network_interface_t *net);
extern network_interface_t *ethernet_init(void);
extern void ethernet_periodic(void);

#endif // defined(NETWORK_ETHERNET_SUPPORTED)

#ifdef __cplusplus
}
#endif

#endif /* ETHERNET_H_ */

/*
 * net_interface.h
 *
 *  Created on: Oct 19, 2023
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

#ifndef NET_INTERFACE_H_
#define NET_INTERFACE_H_
#ifdef __cplusplus
extern "C" {
#endif

#include <network.h>

extern int NetInterface_Transmit_DataPacket(const network_packet_info_t *np, uint8_t *data, uint16_t length, uint32_t timeout_ms);
extern int NetInterface_Transmit_Buffer(const network_packet_info_t *np, buffer_header_t *mb, uint32_t timeout_ms);

extern int NetInterface_IsUp(const network_interface_t *net);
extern int NetInterface_NegotiationFinished(const network_interface_t *net);
extern int NetInterface_AddHardwareHeaders(const network_packet_info_t *np, uint8_t *buffer, const int is_broadcast);

#if defined(NETWORK_IPV4_SUPPORTED)
extern int NetInterface_IsIpv4Up(const network_interface_t *net);
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
extern int NetInterface_HasIpv6LocalAddress(const network_interface_t *net);
extern int NetInterface_HasIpv6Router(const network_interface_t *net);
extern int NetInterface_HasIpv6SlaacAddress(const network_interface_t *net);
#endif

extern network_interface_t *NetworkInterfaces[];
extern int NetInterface_IndexOf(const network_interface_t *net);

extern uint32_t NetInterface_LowLevelPacketBufferCount(const network_interface_t *net);

#ifdef __cplusplus
}
#endif

#endif /* NET_INTERFACE_H_ */

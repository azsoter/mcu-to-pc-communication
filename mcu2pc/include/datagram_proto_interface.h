/*
* datagram_proto_interface.h
*
*  Created on: Dec. 16, 2022
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*      Copyright (c) Andras Zsoter 2022--2025.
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

#ifndef DATAGRAM_PROTO_INTERFACE_H_
#define DATAGRAM_PROTO_INTERFACE_H_
#ifdef __cplusplus
extern "C" {
#endif

extern int AddLowerLevelHeadersToDatagram(DatagramHandler_t *dgh, uint8_t *buffer, uint16_t length);
extern void SetDatagramPayloadOffset(DatagramHandler_t *dgh, network_packet_info_t *np);
extern int FillConnectionDetailsForDatagramProtocol(network_packet_info_t *details, network_interface_t *net, ip_address_t peer_ip, int use_ipv6);
extern int TransmitDatagram(DatagramHandler_t *dgh, uint8_t *buffer, uint16_t length);
extern int TransmitDatagramMB(DatagramHandler_t *dgh, buffer_header_t *mb);
extern uint32_t DatagramGetUnacknowledgedWindowSize(network_interface_t *net);

// The assumption is that this counts in milliseconds.
extern uint32_t DatagramTimeStampTime(void);

#ifdef __cplusplus
}
#endif
#endif /* DATAGRAM_PROTO_INTERFACE_H_ */

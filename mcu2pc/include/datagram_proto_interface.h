/*
 * datagram_proto_interface.h
 *
 *  Created on: Dec. 16, 2022
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *      Copyright (c) Andras Zsoter 2020-2023. All rights reserved.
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

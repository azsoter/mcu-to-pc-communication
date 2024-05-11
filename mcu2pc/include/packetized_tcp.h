/*
 * packetized_tcp.h
 *
 *  Created on: Dec 27, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
 */

#ifndef PACKETIZED_TCP_H_
#define PACKETIZED_TCP_H_

#ifdef __cplusplus
extern "C" {
#endif

extern void packetized_tcp_ReceiverLoop(PacketizedProtoHandler_t *pph);
extern int packetized_tcp_InitConnection(PacketizedProtoHandler_t *pph, uint8_t *buffer, uint32_t bufferLength);

#ifdef __cplusplus
}
#endif

#endif /* PACKETIZED_TCP_H_ */

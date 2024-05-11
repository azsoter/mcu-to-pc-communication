/*
 * packetized_serial.h
 *
 *  Created on: Sep 24, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
 */

#ifndef PACKETIZED_SERIAL_H_
#define PACKETIZED_SERIAL_H_

#ifdef __cplusplus
extern "C" {
#endif

extern int packetized_serial_InitConnection(PacketizedProtoHandler_t *pph, Serial_t *dev, uint8_t *buffer, uint32_t bufferLength);
extern void packetized_serial_ReceiverLoop(PacketizedProtoHandler_t *pph);

#ifdef __cplusplus
}
#endif

#endif /* PACKETIZED_SERIAL_H_ */

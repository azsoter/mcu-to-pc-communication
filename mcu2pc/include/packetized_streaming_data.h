/*
 * streaming_data.h
 *
 *  Created on: Nov 25, 2023
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2023-2024. All rights reserved.
 */

#ifndef PACKETIZED_STREAMING_DATA_H_
#define PACKETIZED_STREAMING_DATA_H_
#ifdef __cplusplus
extern "C" {
#endif

#include <packetized.h>

#if defined(CONFIG_SUPPORT_STREAMING)

extern int packetized_Processheader_Streaming(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, uint8_t **buffer);
extern int packetized_ProcessPayload_Streaming(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, const uint8_t *buffer);
extern int packetized_Handle_Solicit_Streaming(PacketizedProtoHandler_t *pph, uint8_t type, const uint8_t * buffer, uint32_t length);
extern int packetized_CleanupUnprocessed_Streaming(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, const uint8_t *buffer);

#endif

#ifdef __cplusplus
}
#endif
#endif /* PACKETIZED_STREAMING_DATA_H_ */

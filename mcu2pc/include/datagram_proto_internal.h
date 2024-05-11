/*
 * datagram_proto_internal.h
 *
 *  Created on: Nov 17, 2023
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *      Copyright (c) Andras Zsoter 2023. All rights reserved.
 */

#ifndef DATAGRAM_PROTO_INTERNAL_H_
#define DATAGRAM_PROTO_INTERNAL_H_

#ifdef __cplusplus
extern "C" {
#endif

//---------------------------------------------------------
// Parameters of this function are already big endian.
extern void CreateDatagramHeaderBE(datagram_header_t *dh , uint8_t type, uint16_t tag, uint32_t offset, uint32_t transaction_id, uint32_t time_stamp);
//---------------------------------------------------------
// Dealing with incoming data and buffers is application specific.
extern buffer_header_t *GetDatagramPayloadBuffer(DatagramHandler_t *dgh, uint16_t tag, int32_t length);
extern int Datagram_DispatchReceivedBuffer(DatagramHandler_t *dgh, uint16_t tag, buffer_header_t *mb);
void Datagram_ReleaseBuffer(buffer_header_t **mb);
//---------------------------------------------------------
extern void AdjustDatagramLength(datagram_header_t *dh, uint16_t payload_Length);
extern int DeliverDatagram(DatagramHandler_t *dgh, uint8_t *dg, uint16_t length, uint32_t transaction_id, uint32_t offset, int retries);
extern void DatagramMicrosecondDelay(uint32_t us_dly);
extern void DatagramAdjustGap(DatagramHandler_t *dgh, uint32_t segment_count, uint32_t retry_count);

#ifdef __cplusplus
}
#endif

#endif /* DATAGRAM_PROTO_INTERNAL_H_ */

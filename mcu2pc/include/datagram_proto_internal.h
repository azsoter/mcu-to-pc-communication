/*
* datagram_proto_internal.h
*
*  Created on: Nov 17, 2023
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2023-2026 rights reserved.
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

#ifndef DATAGRAM_PROTO_INTERNAL_H_
#define DATAGRAM_PROTO_INTERNAL_H_

#ifdef __cplusplus
extern "C" {
#endif

//---------------------------------------------------------
// Parameters of this function are already big endian.
extern void CreateDatagramHeaderBE(datagram_header_t *dh , uint8_t type, uint16_t tag, uint32_t offset, uint32_t transaction_id, uint32_t time_stamp);
// --------------------------------------------------------
// Set time stamp to the curent time.
extern void UpdateDatagramTimeStamp(datagram_header_t *dh);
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

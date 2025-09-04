/*
* streaming_data.h
*
*  Created on: Nov 25, 2023
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2023-2025.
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

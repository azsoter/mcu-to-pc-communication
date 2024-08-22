/*
* streaming_data.c
*
*  Created on: Nov 25, 2023
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2023.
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

#include <packetized_streaming_data.h>

#if defined(CONFIG_SUPPORT_STREAMING)

int packetized_Processheader_Streaming(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, uint8_t **buffer)
{
	switch(extended_type)
	{
		case (PACKET_TYPE_STREAMING_START):
			return packetized_AttempToUseInternalBuffer(pph, h, buffer);

		case (PACKET_TYPE_STREAMING_STOP):
			return packetized_AttempToUseInternalBuffer(pph, h, buffer);

		default:
			break;
	}
	return PACKET_HEADER_PROCESS_UNKNOWN;	// Packet wasn't processed, it is not recognized.
}

int packetized_Handle_Solicit_Streaming(PacketizedProtoHandler_t *pph, uint8_t type, const uint8_t * buffer, uint32_t length)
{
	return -1;
}

int packetized_ProcessPayload_Streaming(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, const uint8_t *buffer)
{
	switch(extended_type)
	{
		case (PACKET_TYPE_STREAMING_START):
			if (h->payloadLength > 0)
			{
				// buffer[0] identifies what we should stream.
				return PACKET_PAYLOAD_PROCESS_SUCCESS;
			}
			break;

		case (PACKET_TYPE_STREAMING_STOP):
			if (h->payloadLength > 0)
			{
				// buffer[0] identifies what we should stop streaming.
				return PACKET_PAYLOAD_PROCESS_SUCCESS;
			}
			break;

		default:
			break;
	}

	return PACKET_PAYLOAD_PROCESS_FAILURE;
}

int packetized_CleanupUnprocessed_Streaming(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, const uint8_t *buffer)
{
	return 0;
}
#endif

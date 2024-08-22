/*
* packetized.c
*
*  Created on: Aug 31, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2024.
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

#include <stdint.h>
#include <os_sys.h>
#include <printing.h>
#include <packetized.h>
#include <packetized_streaming_data.h>
#include <system_time.h>

// ----------------
void packetized_printHeader(const PacketHeader_t *h)
{
	PRINTF("Start  = 0x%02x\r\n", h->start);
	PRINTF("Info   = 0x%02x\r\n", h->packetInfo);
	PRINTF("Type   = 0x%02x\r\n", h->packetType);
	PRINTF("ChkSum = 0x%02x\r\n", h->checksum);
	PRINTF("Length = 0x%08x\r\n", h->payloadLength);

	//PUTS("Start  = "); PrintHex(h->start);
	//PUTS("Info   = "); PrintHex(h->packetInfo);
	//PUTS("Type   = "); PrintHex(h->packetType);
	//PUTS("ChkSum = "); PrintHex(h->checksum);
	//PUTS("Length = "); PrintHex(h->payloadLength);
}
// ----------------
#include <string.h>
#include <cli.h>
// -----------------------------------
int packetized_VerifyChecksum(const PacketHeader_t *header)
{
	const uint8_t *p = (const uint8_t *)header;
	if (0 != (uint8_t)(p[0] + p[1] + p[2] + p[3] + p[4] + p[5] + p[6] + p[7]))
	{
		return -1;
	}
	return 0;
}

int packetized_IsAckPacket(const PacketHeader_t *h)
{
	return (0 != (h->packetInfo & (PACKET_INFO_FLAGS_REPLY_MASK)));
}

PacketHeader_t *packetized_MakeHeader(PacketHeader_t *header, uint8_t info, uint8_t type, uint32_t length)
{
	uint8_t *p = (uint8_t *)header;
	uint8_t sum;
	header->start = PACKET_START_BYTE;
	header->packetInfo = info;
	header->packetType = type;
	header->payloadLength = length;
	sum = header->start + header->packetInfo + header->packetType + p[4] + p[5] + p[6] + p[7];
	header->checksum = (uint8_t)(0 - sum);
	return header;
}

// Does the other side expect an ACK for this packet.
int packetized_WantsAck(const PacketHeader_t *header)
{
	if (0 != (header->packetInfo & (PACKET_INFO_FLAGS_REPLY_MASK)))
	{
		return 0; // We never ACK an ACK (REPLY) packet.
	}

	return (0 != (header->packetInfo & (PACKET_INFO_WANTS_ACK)));
}

//PacketHeader_t *packetized_NeedsAck(PacketHeader_t *header)
//{
//	header->packetInfo |= (PACKET_INFO_WANTS_ACK_BIT);
//	return header;
//}

PacketHeader_t *packetized_MakeReply(PacketHeader_t *header, uint8_t info, uint8_t type, uint32_t length)
{
	return packetized_MakeHeader(header, (info & (PACKET_ROUTING_MASK)) | (PACKET_INFO_FLAGS_REPLY), type, length);
}

PacketHeader_t *packetized_MakeNackUnknown(PacketHeader_t *header, uint8_t info, uint16_t type)
{
	return packetized_MakeHeader(header, (info & (PACKET_ROUTING_MASK)) | (PACKET_INFO_FLAGS_NACK_UNKNOWN), type, 0);
}

PacketHeader_t *packetized_MakeNackError(PacketHeader_t *header, uint8_t info, uint16_t type, uint32_t length)
{
	return packetized_MakeHeader(header, (info & (PACKET_ROUTING_MASK)) | (PACKET_INFO_FLAGS_NACK_ERROR), type, length);
}

PacketHeader_t *packetized_MakeNackDamaged(PacketHeader_t *header, uint8_t info, uint16_t type)
{
	return packetized_MakeHeader(header, (info & (PACKET_ROUTING_MASK)) | (PACKET_INFO_FLAGS_NACK_DAMAGED), type, 0);
}
// -------------------------------------------------------------------------------------------------------------------------
int packetized_SendPacket(struct PacketizedProtoHandler *pph, const struct PacketHeader *header, const uint8_t *buffer)
{
	int res;
	OS_SYS_ASSERT(0 != pph);
	OS_SYS_GETSEMAPHORE(pph->transmitterLock, OS_SYS_TIMEOUT_FOREVER); // Acquire lock.
	res = pph->sendPacket(pph, header, buffer);
	OS_SYS_POSTSEMAPHORE(pph->transmitterLock); // Release lock.
	return res;
}

int packetized_SendNackUnknown(struct PacketizedProtoHandler *pph, const PacketHeader_t *sourceHeader)
{
	PacketHeader_t header;
	OS_SYS_ASSERT(0 != sourceHeader);
	if (packetized_IsAckPacket(sourceHeader))
	{
		return 1;	// Do not ACK an ACK packet.
	}
	packetized_MakeNackUnknown(&header, sourceHeader->packetInfo & (PACKET_ROUTING_MASK), sourceHeader->packetType);
	return packetized_SendPacket(pph, &header, 0);
}

int packetized_SendNackError(struct PacketizedProtoHandler *pph, const PacketHeader_t *sourceHeader)
{
	PacketHeader_t header;
	OS_SYS_ASSERT(0 != sourceHeader);
	if (packetized_IsAckPacket(sourceHeader))
	{
		return 1;	// Do not ACK an ACK packet.
	}
	packetized_MakeNackError(&header, sourceHeader->packetInfo & (PACKET_ROUTING_MASK), sourceHeader->packetType, 0);
	return packetized_SendPacket(pph, &header, 0);
}

int packetized_SendNackDamaged(struct PacketizedProtoHandler *pph, const PacketHeader_t *sourceHeader)
{
	PacketHeader_t header;
	OS_SYS_ASSERT(0 != sourceHeader);
	if (packetized_IsAckPacket(sourceHeader))
	{
		return 1;	// Do not ACK an ACK packet.
	}
	packetized_MakeNackDamaged(&header, sourceHeader->packetInfo & (PACKET_ROUTING_MASK), sourceHeader->packetType);
	return packetized_SendPacket(pph, &header, 0);
}

int packetized_SendReply(struct PacketizedProtoHandler *pph, const PacketHeader_t *sourceHeader, const uint8_t *buffer, uint32_t length)
{
	PacketHeader_t header;
	OS_SYS_ASSERT(0 != sourceHeader);
	if (packetized_IsAckPacket(sourceHeader))
	{
		return 1;	// Do not ACK an ACK packet.
	}
	packetized_MakeReply(&header, sourceHeader->packetInfo & (PACKET_ROUTING_MASK), sourceHeader->packetType, length);
	return packetized_SendPacket(pph, &header, buffer);
}

// Used for things such as responding to commands, etc. with a status (ACK or NAK Error).
int packetized_SendResponsePacket(PacketizedProtoHandler_t *pph, int8_t isError, uint8_t routing, uint8_t type, const uint8_t *buffer, uint32_t length)
{
	PacketHeader_t header;
	if (isError)
	{
		packetized_MakeNackError(&header, routing & (PACKET_ROUTING_MASK), type, length);
	}
	else
	{
		packetized_MakeReply(&header, routing & (PACKET_ROUTING_MASK), type, length);
	}
	return packetized_SendPacket(pph, &header, buffer);
}
// ------------------------------------------------------------------------------------------------------------------------------------------
int packetized_SendEchoRequest(struct PacketizedProtoHandler *pph, const char *message)
{
	PacketHeader_t header;
	size_t len = strlen(message);
	packetized_MakeHeader(&header, PACKET_ROUTING_SYSTEM | PACKET_INFO_WANTS_ACK, PACKET_TYPE_SYSTEM_ECHO_REQUEST, len);
	return packetized_SendPacket(pph, &header, (const uint8_t *)message);
}
// ------------------------------------------------------------------------------------------------------------------------------------------
int packetized_SendPrintedText(struct PacketizedProtoHandler *pph, uint8_t type, const char *message)
{
	PacketHeader_t header;
	size_t len = strlen(message);
	packetized_MakeHeader(&header, PACKET_ROUTING_SYSTEM, type, len);
	return packetized_SendPacket(pph, &header, (const uint8_t *)message);
}

int packetized_SendDebugPrint(struct PacketizedProtoHandler *pph, const char *message)
{
	return packetized_SendPrintedText(pph, PACKET_TYPE_SYSTEM_DEBUG_PRINT, message);
}

int packetized_SendPrint(struct PacketizedProtoHandler *pph, const char *message)
{
	return packetized_SendPrintedText(pph, PACKET_TYPE_SYSTEM_STDOUT_PRINT, message);
}

int packetized_SendErrorPrint(struct PacketizedProtoHandler *pph, const char *message)
{
	return packetized_SendPrintedText(pph, PACKET_TYPE_SYSTEM_STDERROR_PRINT, message);
}
// ==========================================================================================================================================
int packetized_AttempToUseInternalBuffer(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint8_t **buffer)
{
	if (h->payloadLength <= pph->internalBufferLength)
	{
		// There is enough buffer space, so tell the upper layers to receive the payload.
		*buffer = pph->internalBuffer;
		return PACKET_HEADER_PROCESS_PENDING;
	} else {
		// Not enough buffer for the payload, the the upper layers that we cannot process the packet.
		return PACKET_HEADER_PROCESS_ERROR;
	}
}

int packetized_Processheader_System(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, uint8_t **buffer)
{
	switch(extended_type)
	{
		case PACKET_REPLY_TYPE(PACKET_TYPE_SYSTEM_ECHO_REQUEST):
			return packetized_AttempToUseInternalBuffer(pph, h, buffer);

		case PACKET_TYPE_SYSTEM_ECHO_REQUEST:
			return packetized_AttempToUseInternalBuffer(pph, h, buffer);

		case PACKET_TYPE_SYSTEM_HANGUP:
			return packetized_AttempToUseInternalBuffer(pph, h, buffer);

		case PACKET_TYPE_SYSTEM_BREAK:
			return packetized_AttempToUseInternalBuffer(pph, h, buffer);

		case PACKET_TYPE_SYSTEM_DEBUG_PRINT:
			return packetized_AttempToUseInternalBuffer(pph, h, buffer);

		case PACKET_TYPE_SYSTEM_GET_PROPERTY:
			return packetized_AttempToUseInternalBuffer(pph, h, buffer);

		case PACKET_TYPE_SYSTEM_SET_PROPERTY:
			return packetized_AttempToUseInternalBuffer(pph, h, buffer);

		case PACKET_TYPE_SYSTEM_REBOOT:
			return packetized_AttempToUseInternalBuffer(pph, h, buffer);

		case PACKET_TYPE_SYSTEM_SOLICIT:
			return packetized_AttempToUseInternalBuffer(pph, h, buffer);

		case PACKET_TYPE_SYSTEM_PROTO_TEST:
			if (h->payloadLength <= sizeof(big_test_buffer))
			{
					// There is enough buffer space, so tell the upper layers to receive the payload.
					*buffer = big_test_buffer;
					return PACKET_HEADER_PROCESS_PENDING;
			} else {
					// Not enough buffer for the payload, the the upper layers that we cannot process the packet.
					return PACKET_HEADER_PROCESS_ERROR;
			}
			break;

		default:
			break;
	}

	return PACKET_HEADER_PROCESS_UNKNOWN;	// Packet wasn't processed, it is not recognized.
}

int packetized_ProcessHeader(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint8_t **buffer)
{
	*buffer = 0;
	uint8_t routing;
	uint16_t extended_type;
	uint8_t flags;
	int res = PACKET_HEADER_PROCESS_UNKNOWN;

	if (0 != packetized_VerifyChecksum(h))
	{
		// Not a valid packet header.
		return PACKET_HEADER_PROCESS_REJECTED;
	}

	routing = (h->packetInfo & (PACKET_ROUTING_MASK));


	extended_type = (256 * (h->packetInfo & PACKET_INFO_FLAGS_REPLY_MASK)) + h->packetType;

	switch (routing)
	{
		case (PACKET_ROUTING_SYSTEM):
			res = packetized_Processheader_System(pph, h, extended_type, buffer);
			break;

#if defined(CONFIG_HAS_CLI)
		case (PACKET_ROUTING_COMMAND):
			res = packetized_Processheader_Command(pph, h, extended_type, buffer);
			break;
#endif

#if defined(CONFIG_SUPPORT_STREAMING)
		case (PACKET_ROUTING_STREAMING):
			res = packetized_Processheader_Streaming(pph, h, extended_type, buffer);
			break;
#endif

		default:
			break;
	}

	if (0 != (h->packetInfo & (PACKET_INFO_FLAGS_REPLY_MASK)))
	{
		// It is a reply packet, need to do something to note that. **TODO**

		if (PACKET_HEADER_PROCESS_UNKNOWN == res)
		{

			if (0 != h->payloadLength)
			{
				return PACKET_HEADER_PROCESS_ERROR;
			}

			flags = (h->packetInfo & (PACKET_INFO_FLAGS_MASK));

			switch (flags)
			{
				case PACKET_INFO_FLAGS_NACK_UNKNOWN:
					// The other side did not recognize the packet.
					res = PACKET_HEADER_PROCESS_FINISHED;
					break;

				case PACKET_INFO_FLAGS_NACK_ERROR:
					// The other side did not process our packet.
					res = PACKET_HEADER_PROCESS_FINISHED;
					break;

				case PACKET_INFO_FLAGS_NACK_DAMAGED:
					// The other side complains that the packet was possibly damaged.
					res = PACKET_HEADER_PROCESS_LOST;
					break;

				default:
					// Simple ACK.
					res = PACKET_HEADER_PROCESS_FINISHED;
					break;
			}
		}

	}

	return res;
}
// ==========================================================================================================================================
// Called instead of packetized_ProcessPayload() if the packed is damaged and cannot be processed.
int packeticed_CleanupUnprocessed(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, const uint8_t *buffer)
{
	uint8_t routing;
	uint16_t extended_type;

	OS_SYS_ASSERT(0 != pph);
	OS_SYS_ASSERT(0 != h);
	OS_SYS_ASSERT(0 != buffer);

	routing = (h->packetInfo & (PACKET_ROUTING_MASK));
	extended_type = (256 * (h->packetInfo & PACKET_INFO_FLAGS_REPLY_MASK)) + h->packetType;

	switch (routing)
	{
		case (PACKET_ROUTING_SYSTEM):
			break;

#if defined(CONFIG_HAS_CLI)
		case (PACKET_ROUTING_COMMAND):
			return packetized_CleanupUnprocessed_Command(pph, h, extended_type, buffer);
#endif
#if defined(CONFIG_SUPPORT_STREAMING)
		case (PACKET_ROUTING_STREAMING):
			return packetized_CleanupUnprocessed_Streaming(pph, h, extended_type, buffer);

#endif
		default:
			break;
	}

	return 0;
}
// -------------------------------------------------------------------------------------
void DBG_PrintCharacters(const uint8_t *buffer, uint32_t length)
{
	uint32_t i;
	for (i = 0; i < length; i++)
	{
		PUTC(buffer[i]);
	}
}

void DBG_Puts(const char *str)
{
	DBG_PrintCharacters((const uint8_t *)str, strlen(str));
}

int packetized_Handle_Solicit_System(PacketizedProtoHandler_t *pph, uint8_t type, const uint8_t * buffer, uint32_t length)
{
	return -1;
}

int packetized_ProcessPayload_System(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, const uint8_t *buffer)
{
	uint16_t property;
	system_time_t time;
	uint8_t tmp_buff[10];

	switch(extended_type)
	{
		case PACKET_REPLY_TYPE(PACKET_TYPE_SYSTEM_ECHO_REQUEST):
			// We should note that there was a reply.
			PUTS("Echo reply:");
			DBG_PrintCharacters(buffer, h->payloadLength); DBG_Puts("\r\n");
			return PACKET_PAYLOAD_PROCESS_FINISHED;

		case PACKET_TYPE_SYSTEM_ECHO_REQUEST:
			PUTS("Echo request:");
			DBG_PrintCharacters(buffer, h->payloadLength); DBG_Puts("\r\n");
			packetized_SendReply(pph, h, buffer, h->payloadLength);
			return PACKET_PAYLOAD_PROCESS_FINISHED;

		case PACKET_TYPE_SYSTEM_HANGUP:
			PUTS("Hangup!\r\n");
			return PACKET_PAYLOAD_PROCESS_FINISHED;

		case PACKET_TYPE_SYSTEM_BREAK:
			PUTS("Break\r\n");
#if defined(CONFIG_HAS_CLI)
			packetized_UserBreak_Command(pph);
#endif
			return PACKET_PAYLOAD_PROCESS_SUCCESS;

		case PACKET_TYPE_SYSTEM_DEBUG_PRINT:
			DBG_PrintCharacters(buffer, h->payloadLength);
			return PACKET_PAYLOAD_PROCESS_SUCCESS;

		case PACKET_TYPE_SYSTEM_GET_PROPERTY:
			property = *((const uint16_t *)buffer);
			property = little_endian_to_host16(property);
			if (PACKETIZED_SYSTEM_PROPERTY_TIME == property)
			{
				time = get_system_time();
				time = host_to_little_endian64(time);
				tmp_buff[0] = buffer[0];
				tmp_buff[1] = buffer[1];
				memcpy(tmp_buff + 2, &time, 8);
				packetized_SendReply(pph, h, tmp_buff, 10);
				return PACKET_PAYLOAD_PROCESS_FINISHED;
			}
			break;

		case PACKET_TYPE_SYSTEM_SET_PROPERTY:
			property = *((const uint16_t *)buffer);
			property = little_endian_to_host16(property);
			if (PACKETIZED_SYSTEM_PROPERTY_TIME == property)
			{
				memcpy(&time, buffer + 2, 8); // memcpy() in case it is not-aligned.
				time = little_endian_to_host64(time);
				set_system_time(time);
				return PACKET_PAYLOAD_PROCESS_SUCCESS;
			}
			break;

		case PACKET_TYPE_SYSTEM_REBOOT:
			if (packetized_WantsAck(h))
			{
				packetized_SendReply(pph, h, (uint8_t *)"Rebooting.",10);
				OS_SYS_MS_SLEEP(500);
			}
			// Any sort of shutdown procedure that would still need to be done before rebooting should be executed here.
			Board_Reboot();
			break;

		case PACKET_TYPE_SYSTEM_SOLICIT:
			if (2 <= h->payloadLength)
			{
				if (buffer[0] == PACKET_ROUTING_SYSTEM)
				{
					if (0 == packetized_Handle_Solicit_System(pph, buffer[1], buffer + 2, h->payloadLength - 2))
					{
						return PACKET_PAYLOAD_PROCESS_SUCCESS;
					}
				}
#if defined(CONFIG_SUPPORT_STREAMING)
				else if (buffer[0] == PACKET_ROUTING_STREAMING)
				{
					if (0 == packetized_Handle_Solicit_Streaming(pph, buffer[1], buffer + 2, h->payloadLength - 2))
					{
						return PACKET_PAYLOAD_PROCESS_SUCCESS;
					}
				}
#endif
#if defined(CONFIG_HAS_CLI)
				else if (buffer[0] == PACKET_ROUTING_COMMAND)
				{
					if (0 == packetized_Handle_Solicit_Command(pph, buffer[1], buffer + 2, h->payloadLength - 2))
					{
						return PACKET_PAYLOAD_PROCESS_SUCCESS;
					}
				}
#endif
			}
			break;

		case PACKET_TYPE_SYSTEM_PROTO_TEST:
			PRINTF("System Protocol test message has been seen. Payload length = %u\r\n", h->payloadLength);
			return PACKET_PAYLOAD_PROCESS_SUCCESS;

	}

	return PACKET_PAYLOAD_PROCESS_FAILURE;
}

int packetized_ProcessPayload(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, const uint8_t *buffer)
{
	uint8_t routing;
	uint16_t extended_type;

	OS_SYS_ASSERT(0 != pph);
	OS_SYS_ASSERT(0 != h);
	OS_SYS_ASSERT(0 != buffer);

	routing = (h->packetInfo & (PACKET_ROUTING_MASK));
	extended_type = (256 * (h->packetInfo & PACKET_INFO_FLAGS_REPLY_MASK)) + h->packetType;

	switch (routing)
	{
		case (PACKET_ROUTING_SYSTEM):
			return packetized_ProcessPayload_System(pph, h, extended_type, buffer);

#if defined(CONFIG_HAS_CLI)
		case (PACKET_ROUTING_COMMAND):
			return packetized_ProcessPayload_Command(pph, h, extended_type, buffer);;
#endif
#if defined(CONFIG_SUPPORT_STREAMING)
		case (PACKET_ROUTING_STREAMING):
			return packetized_ProcessPayload_Streaming(pph, h, extended_type, buffer);
#endif
		default:
			break;

	}

	return PACKET_PAYLOAD_PROCESS_FAILURE;
}

int packetized_ioctl(struct PacketizedProtoHandler *pph, uint32_t request, void *p)
{
	OS_SYS_ASSERT(0 != pph);

	if (0 != pph->ioctl)
	{
		return pph->ioctl(pph, request, p);
	}

	return -1;
}

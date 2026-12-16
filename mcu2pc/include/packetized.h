/*
* packetized.h
*
*  Created on: Aug 31, 2020
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2020-2025.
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

#ifndef PACKETIZED_H_
#define PACKETIZED_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <os_sys.h>
#include <background_worker.h>

//#define PACKETIZED_VERBOSE

// Framing is for synchronization purposes only.
// They are not escaped inside packets.
// Chosen 7 bit values. But they really could be anything.
#define PACKET_END_BYTE		0x7D	// This is the '}' character.
#define PACKET_START_BYTE	0x7B	// This is the '{' character.

#define PACKET_INFO_FLAGS_MASK					0xE0
#define PACKET_INFO_FLAGS_REQUEST				0x00
#define PACKET_INFO_FLAGS_REPLY					0x80
#define PACKET_INFO_FLAGS_REPLY_MASK			0x80
#define PACKET_INFO_FLAGS_NACK_UNKNOWN			0xC0	// Unrecognized packet.
#define PACKET_INFO_FLAGS_NACK_ERROR			0xA0	// Payload is longer than the available buffer, operation has failed, etc.
#define PACKET_INFO_FLAGS_NACK_DAMAGED			0xE0	// Payload appears to be damaged in some way, a resend may work.

#define PACKET_INFO_WANTS_ACK					0x40	// Only valid fore requests, not for response/ACK packets.

#define PACKET_INFO_USE_CRC						0x10

#define PACKET_ROUTING_MASK						0x0F	// Some routing info.
#define PACKET_ROUTING_SYSTEM					0x00	// Echo requests, console I/O.
#define PACKET_ROUTING_COMMAND					0x01	// Command execution subsystem.
#define PACKET_ROUTING_STREAMING				0x02	// Streaming data, telemetry, live video if applicable, etc.

#define PACKET_REPLY_TYPE(T) (((PACKET_INFO_FLAGS_REPLY_MASK) * 256) + (T))

PACKED_STRUCTURE(struct PacketHeader
{
	uint8_t	 start;			// Packet start byte.
	uint8_t  packetInfo;	// Flags, etc.
	uint8_t  packetType;	// What is this packet for.
	uint8_t  checksum;		// Header checksum, to make the header add up to zero.
	uint32_t payloadLength;
});

typedef struct PacketHeader PacketHeader_t;

#define PACKET_TYPE_SYSTEM_ECHO_REQUEST				0x00
#define PACKET_TYPE_SYSTEM_HANGUP					0x01
#define PACKET_TYPE_SYSTEM_BREAK					0x02
#define PACKET_TYPE_SYSTEM_DEBUG_PRINT				0x03
#define PACKET_TYPE_SYSTEM_STDOUT_PRINT				0x04
#define PACKET_TYPE_SYSTEM_STDERROR_PRINT			0x05
#define PACKET_TYPE_SYSTEM_GET_PROPERTY				0x06
#define PACKET_TYPE_SYSTEM_SET_PROPERTY				0x07
#define PACKET_TYPE_SYSTEM_REBOOT					0x08
#define PACKET_TYPE_SYSTEM_SOLICIT					0x09 // Generic request, ask the other side to send the specified information.
#define PACKET_TYPE_SYSTEM_PROTO_TEST				0xFF
// -----------------------------------------------------
#define PACKETIZED_SYSTEM_PROPERTY_TIME				0x4D54 /* TM */
// ------------------------------------------------------------------
// These are interpreted by the "default" Command Line Interpreter (CLI).
// Probably on most embedded systems there would not be more than one scripting engine.
// Still, do we need any more types that define scripting language, etc?
//
#define PACKET_TYPE_COMMAND_CLI						0x00 // Text to be interpreted by a CLI (send response in one packet).
#define PACKET_TYPE_COMMAND_CLI_CONSOLE				0x01 // Text to be interpreted by a CLI (human interaction).
#define PACKET_TYPE_COMMAND_CLI_SCRIPT_TEXT			0x02 // Text to be interpreted by a CLI, just buffer it (to be run later).
// ------------------------------------------------------------------
#define PACKET_TYPE_STREAMING_START					0x00 // Start streaming a particular (specified) type of data.
#define PACKET_TYPE_STREAMING_STOP					0x01 // Stop streaming a particular (specified) type of data.
// ------------------------------------------------------------------
#define PACKETIZED_IOCTL_DATAGRAM_XXXX				0x00020000
// ------------------------------------------------------------------
struct PacketizedProtoHandler
{
	void *dev;
	OS_SYS_Semaphore transmitterLock;
#if defined(PACKETIZED_DATAGRAM_CRC_IN_BACKGROUND)
	background_chore_t bg_chore; // For calculating CRC in the background.
#endif
	uint8_t *internalBuffer;
	uint32_t internalBufferLength;
#if 0
	int (*receiveHeader)(struct PacketizedProtoHandler *, struct PacketHeader *);
	int (*receivePayload)(struct PacketizedProtoHandler *, uint8_t *, uint32_t length);
	int (*transmitHeader)(struct PacketizedProtoHandler *, const struct PacketHeader *);
	int (*transmitPayload)(struct PacketizedProtoHandler *, const uint8_t *, uint32_t length);
#endif
	int (*sendPacket)(struct PacketizedProtoHandler *pph, const struct PacketHeader *header, const uint8_t *buffer);
	int (*ioctl)(struct PacketizedProtoHandler *pph, uint32_t request, void *p);
};
typedef struct PacketizedProtoHandler PacketizedProtoHandler_t;

// extern int packetized_VerifyChecksum(const PacketHeader_t *header);
extern PacketHeader_t *packetized_MakeHeader(PacketHeader_t *header, uint8_t info, uint8_t type, uint32_t length);
extern PacketHeader_t *packetized_MakeReply(PacketHeader_t *header, uint8_t info, uint8_t type, uint32_t length);
extern PacketHeader_t *packetized_MakeNackUnknown(PacketHeader_t *header, uint8_t info, uint16_t type);
extern PacketHeader_t *packetized_MakeNackError(PacketHeader_t *header, uint8_t info, uint16_t type, uint32_t length);
extern PacketHeader_t *packetized_MakeNackDamaged(PacketHeader_t *header, uint8_t info, uint16_t type);

extern void packetized_printHeader(const PacketHeader_t *h); // For debugging.

extern int packetized_WantsAck(const PacketHeader_t *header);
extern int packetized_AttempToUseInternalBuffer(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint8_t **buffer);

extern int packetized_ioctl(struct PacketizedProtoHandler *pph, uint32_t request, void *p);
extern int packetized_SendPacket(struct PacketizedProtoHandler *pph, const struct PacketHeader *header, const uint8_t *buffer);
extern int packetized_SendNackError(struct PacketizedProtoHandler *pph, const PacketHeader_t *sourceHeader);
extern int packetized_SendNackUnknown(struct PacketizedProtoHandler *pph, const PacketHeader_t *sourceHeader);
extern int packetized_SendNackDamaged(struct PacketizedProtoHandler *pph, const PacketHeader_t *sourceHeader);
// extern int packetized_SendReply(struct PacketizedProtoHandler *pph, uint8_t info, uint8_t type, const uint8_t *buffer, uint32_t length);
extern int packetized_SendReply(struct PacketizedProtoHandler *pph, const PacketHeader_t *sourceHeader, const uint8_t *buffer, uint32_t length);
extern int packetized_SendResponsePacket(PacketizedProtoHandler_t *pph, int8_t isError, uint8_t routing, uint8_t type, const uint8_t *buffer, uint32_t length);

extern int packetized_SendEchoRequest(struct PacketizedProtoHandler *pph, const char *message);

extern int packetized_SendPrint(struct PacketizedProtoHandler *pph, const char *message);
extern int packetized_SendErrorPrint(struct PacketizedProtoHandler *pph, const char *message);
extern int packetized_SendDebugPrint(struct PacketizedProtoHandler *pph, const char *message);

// Processing incoming packets.

#define PACKET_HEADER_PROCESS_REJECTED -1	/* It is not a packet, etc. */
#define PACKET_HEADER_PROCESS_FINISHED  0   /* No further action is needed. */
#define PACKET_HEADER_PROCESS_PENDING   1   /* Proceed to read payload. */
#define PACKET_HEADER_PROCESS_UNKNOWN   2	/* Packet type unknown. */
#define PACKET_HEADER_PROCESS_ERROR     3	/* Error with packet */
#define PACKET_HEADER_PROCESS_LOST		4	/* Other side says the previous packet was damaged. */

#define PACKET_PAYLOAD_PROCESS_FAILURE  -1  /* Operation has failed, report back an error. */
#define PACKET_PAYLOAD_PROCESS_FINISHED  0 	/* Completely done, nothing more to do. */
#define PACKET_PAYLOAD_PROCESS_SUCCESS   1  /* Operation has succeeded. */

extern int packetized_ProcessHeader(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint8_t **buffer);
extern int packetized_ProcessPayload(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, const uint8_t *buffer);
extern int packeticed_CleanupUnprocessed(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, const uint8_t *buffer);

#ifdef __cplusplus
}
#endif

#endif /* PACKETIZED_H_ */

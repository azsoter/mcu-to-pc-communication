/*
* packetized_serial.c
*
*  Created on: Aug 31, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2023.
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
#include <serial.h>
#include <packetized.h>
#include <packetized_serial.h>
#include <calculate_crc.h>
// Low level I/O, for serial.
// ------------------- Transmitting --------------------------------
int packetized_serial_SendByteRaw(PacketizedProtoHandler_t *pph, uint8_t b)
{
	OS_SYS_ASSERT(0 != pph);
	serial_putchar((Serial_t *)(pph->dev), b);
	return 0;
}

int packetized_serial_SendRaw(PacketizedProtoHandler_t *pph, const uint8_t *buffer, uint32_t length)
{
	uint32_t i;
	OS_SYS_ASSERT(0 != pph);
	if ((0 == buffer) && (0 != length))
	{
		return -2;
	}

	for (i = 0; i < length; i++)
	{
		serial_putchar((Serial_t *)(pph->dev), buffer[i]);
	}

	return 0;
}

int packetized_serial_SendPacket_unlocked(PacketizedProtoHandler_t *pph, const PacketHeader_t *ph, const uint8_t *payLoad)
{
	int res;
	int fail = 0;

    uint32_t crc;
    PacketHeader_t header;

	OS_SYS_ASSERT(0 != pph);
	OS_SYS_ASSERT(0 != ph);

	header = *ph;
	header.payloadLength = host_to_little_endian32(header.payloadLength);

	res = packetized_serial_SendRaw(pph, (const uint8_t *)&header, sizeof(PacketHeader_t));

	if (0 != res)
	{
		return res;
	}

	res = packetized_serial_SendRaw(pph, payLoad, ph->payloadLength);
	fail = fail || (0 != res);

	if (0 != (ph->packetInfo & PACKET_INFO_USE_CRC))
	{
		crc = calculate_crc(payLoad, ph->payloadLength);

		res = packetized_serial_SendByteRaw(pph, (uint8_t)(0xFF & crc));
		fail = fail || (0 != res);
		res = packetized_serial_SendByteRaw(pph, (uint8_t)(0xFF & (crc >> 8)));
		fail = fail || (0 != res);
		res = packetized_serial_SendByteRaw(pph, (uint8_t)(0xFF & (crc >> 16)));
		fail = fail || (0 != res);
		res = packetized_serial_SendByteRaw(pph, (uint8_t)(0xFF & (crc >> 24)));
		fail = fail || (0 != res);
	}
	res = packetized_serial_SendByteRaw(pph, PACKET_END_BYTE);
	fail = fail || (0 != res);

	return (0 == fail) ? 0 : -1;
}


// ------------------- Receiving --------------------------------
int packetized_serial_ReceiveRawByte(PacketizedProtoHandler_t *pph)
{
	OS_SYS_ASSERT(0 != pph);
	return serial_getchar((Serial_t *)(pph->dev));
}

int packetized_serial_ReceiveRaw(PacketizedProtoHandler_t *pph, uint8_t *buffer, uint32_t length)
{
	uint32_t i;
	OS_SYS_ASSERT(0 != pph);

	if ((0 == buffer) && (0 != length))
	{
		return -2;
	}

	for (i = 0; i < length; i++)
	{
		buffer[i] = serial_getchar((Serial_t *)(pph->dev));
	}

	return 0;
}

int packetized_serial_FindStart(PacketizedProtoHandler_t *pph)
{
	uint8_t b;
	do {
		b = packetized_serial_ReceiveRawByte(pph);
#if defined(PACKETIZED_VERBOSE)
		PUTC(b);
#endif
	} while ((PACKET_START_BYTE) != b);

	return 0;
}

int packetized_serial_ReceiveEndByte(PacketizedProtoHandler_t *pph)
{
	uint8_t b;
	b = packetized_serial_ReceiveRawByte(pph);
	return ((PACKET_END_BYTE) == b) ? 0 : -1;
}

int packetized_serial_ReceiveHeader(PacketizedProtoHandler_t *pph, PacketHeader_t *header)
{
	int res;

	res = packetized_serial_FindStart(pph);

	if (0 == res)
	{
		res = packetized_serial_ReceiveRaw(pph, ((uint8_t *)header)+1, sizeof(PacketHeader_t) - 1);
		header->start = PACKET_START_BYTE;
		header->payloadLength = little_endian_to_host32(header->payloadLength);
	}

	return res;
}

int packetized_serial_ReceivePayload(PacketizedProtoHandler_t *pph, uint8_t *buffer, PacketHeader_t *header)
{
	int res;
	uint32_t crc_incoming;
	uint32_t crc_calculated;

	OS_SYS_ASSERT(0 != pph);
	OS_SYS_ASSERT(0 != header);

	if (0 != header->payloadLength)
	{
		OS_SYS_ASSERT(0 != buffer);
		res = packetized_serial_ReceiveRaw(pph, buffer, header->payloadLength);
		if (0 != res)
		{
			return res;
		}
	}

    if (0 != (header->packetInfo & PACKET_INFO_USE_CRC))
    {
    	crc_incoming = packetized_serial_ReceiveRawByte(pph) +
    			       (((uint32_t)packetized_serial_ReceiveRawByte(pph)) << 8) +
					   (((uint32_t)packetized_serial_ReceiveRawByte(pph)) << 16) +
					   (((uint32_t)packetized_serial_ReceiveRawByte(pph)) << 24);

    	crc_calculated = calculate_crc(buffer, header->payloadLength);

    	if (crc_incoming != crc_calculated)
    	{
#if defined(PACKETIZED_VERBOSE)
    		PUTS("CRC did not match!\r\n");
#endif
    		return -1;
    	}
    	else
    	{
#if defined(PACKETIZED_VERBOSE)
    		PUTS("CRC OK.\r\n");
#endif
    	}
    }

    return packetized_serial_ReceiveEndByte(pph);
}

int packetized_serial_SkipIncomingBytes(PacketizedProtoHandler_t *pph, uint32_t length)
{
	uint32_t i;

	OS_SYS_ASSERT(0 != pph);

	for (i = 0; i < length; i++)
	{
		packetized_serial_ReceiveRawByte(pph);
	}

	return 0;
}
// --------------------------------------------------------------------------------

void packetized_serial_ReceiverLoop(PacketizedProtoHandler_t *pph)
{
	int done = 0;
	int res;
	PacketHeader_t header;
	uint8_t *buffer;
	OS_SYS_ASSERT(0 != pph);
	while (!done)
	{
		res = packetized_serial_ReceiveHeader(pph, &header);

		if (0 == res)
		{
#if defined(PACKETIZED_VERBOSE)
			packetized_printHeader(&header);
#endif
			res = packetized_ProcessHeader(pph, &header, &buffer);

#if defined(PACKETIZED_VERBOSE)
			PUTS("packetized_ProcessHeader() = "); PrintHex(res);
#endif
			switch(res)
			{
			case PACKET_HEADER_PROCESS_REJECTED:
				// Data that came is not an actual header, treat it as garbage.
				// Not much to do, keep hunting for a packet.......
				break;

			case PACKET_HEADER_PROCESS_PENDING:
				// Need to read the payload.
				res = packetized_serial_ReceivePayload(pph, buffer, &header);
#if defined(PACKETIZED_VERBOSE)
				PUTS("packetized_serial_ReceivePayload() = "); PrintHex(res);
#endif
				if (0 == res)
				{
					// Successfully received the payload, let's do something with it.
					res = packetized_ProcessPayload(pph, &header, buffer);
					if (PACKET_PAYLOAD_PROCESS_FAILURE == res)
					{
						// Operation has failed.
						packetized_SendNackError(pph, &header);
					} else if (PACKET_PAYLOAD_PROCESS_SUCCESS == res)
					{
						// Packet was processed and acted upon successfully.
						// Nothing was sent over the wire.
						// if (0 != (header.packetInfo & PACKET_INFO_WANTS_ACK))
						if (packetized_WantsAck(&header))
						{
							// If the other party wants it, send a reply header with no payload as an acknowledgment.
							packetized_SendReply(pph, &header, 0, 0);
						}
					}
				} else {
					// Receiving payload has failed (e.g. we lost bytes and can't find the end byte).
					packetized_SendNackDamaged(pph, &header);
					// Perform any cleanup as needed.
					packeticed_CleanupUnprocessed(pph, &header, buffer);
				}

				break;

			case PACKET_HEADER_PROCESS_UNKNOWN:
				// It was a valid packet with a type we don't recognize.
				// Try to read the payload bytes and discard them.
				packetized_serial_SkipIncomingBytes(pph, header.payloadLength);
				packetized_serial_ReceiveEndByte(pph);
				// Tell the other side that we don't recognize this packet.
				packetized_SendNackUnknown(pph, &header);
				break;

			case PACKET_HEADER_PROCESS_ERROR:
				// It was a valid packet that we do recognize, but cannot process it because of some limitation,
				// such as not enough buffer space, etc.
				// Try to read the payload bytes and discard them.
				packetized_serial_SkipIncomingBytes(pph, header.payloadLength);
				packetized_serial_ReceiveEndByte(pph);
				// Tell the other side what has just happened.
				packetized_SendNackError(pph, &header);
				break;

			case PACKET_HEADER_PROCESS_FINISHED:
				// The packet was only a header that some layer has already processed, there is no need to deal with
				// the packet body. We do read the end byte, and then just do nothing.
				packetized_serial_ReceiveEndByte(pph);
				break;

			case PACKET_HEADER_PROCESS_LOST:
				// The last packet we have sent was possibly damaged or lost.
				// We could try to resent, but it is an application decision, implement something later.
				packetized_serial_ReceiveEndByte(pph);
				break;
			}
		}
	}
}
// --------------------------------------------------------------------------------
int packetized_serial_InitConnection(PacketizedProtoHandler_t *pph, Serial_t *dev, uint8_t *buffer, uint32_t bufferLength)
{
	OS_SYS_ASSERT(0 != pph);
	pph->dev = dev;
	pph->internalBuffer = buffer;
	pph->internalBufferLength = bufferLength;
	OS_SYS_CREATESEMAPHORE(pph->transmitterLock, 1);
#if 0
	pph->receiveHeader = packetized_serial_ReceiveHeader;
	pph->receivePayload = packetized_serial_ReceivePayload;
	pph->transmitHeader = packetized_serial_TransmitHeader;
	pph->transmitPayload = packetized_serial_TransmitPayload;
#endif
	pph->sendPacket = packetized_serial_SendPacket_unlocked;
	pph->ioctl = 0;
	return 0;
}

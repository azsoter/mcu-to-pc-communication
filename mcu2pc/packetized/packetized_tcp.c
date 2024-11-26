/*
* packetized_tcp.c
*
*  Created on: Dec 27, 2020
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
#include <packetized.h>
#include <socket.h>
#include <net_utils.h>
#include <packetized_tcp.h>
#include <calculate_crc.h>

// -------------------- Sending  --------------------------------
int packetized_tcp_SendRaw(PacketizedProtoHandler_t *pph, const uint8_t *buffer, uint32_t length)
{
	int res;
	int sd;

	OS_SYS_ASSERT(0 != pph);

	if ((0 == buffer) && (0 != length))
	{
		return -2;
	}

	sd = (int)(pph->dev);

	res = socket_send(sd, buffer, length, MSG_WAITALL);
	return (0 < res) ? 0 : -1;
}

int packetized_tcp_SendByteRaw(PacketizedProtoHandler_t *pph, uint8_t b)
{
	return packetized_tcp_SendRaw(pph, &b, 1);
}

int packetized_tcp_SendPacket_unlocked(PacketizedProtoHandler_t *pph, const PacketHeader_t *ph, const uint8_t *payLoad)
{
	int res;
    uint32_t crc;
    PacketHeader_t header;

	OS_SYS_ASSERT(0 != pph);
	OS_SYS_ASSERT(0 != ph);


	header = *ph;
	header.payloadLength = host_to_little_endian32(header.payloadLength);

	res = packetized_tcp_SendRaw(pph, (const uint8_t *)&header, sizeof(PacketHeader_t));

	if (0 != res)
	{
		return res;
	}

	res = packetized_tcp_SendRaw(pph, payLoad, ph->payloadLength);

	if (0 != res)
	{
		return res;
	}


	if (0 != (ph->packetInfo & PACKET_INFO_USE_CRC))
	{
		crc = calculate_crc(payLoad, ph->payloadLength);
		res = packetized_tcp_SendByteRaw(pph, (uint8_t)(0xFF & crc));
		if (0 != res)
		{
			return res;
		}

		res = packetized_tcp_SendByteRaw(pph, (uint8_t)(0xFF & (crc >> 8)));
		if (0 != res)
		{
			return res;
		}

		res = packetized_tcp_SendByteRaw(pph, (uint8_t)(0xFF & (crc >> 16)));
		if (0 != res)
		{
			return res;
		}
		res = packetized_tcp_SendByteRaw(pph, (uint8_t)(0xFF & (crc >> 24)));

		if (0 != res)
		{
			return res;
		}
	}

	return 0;
}
// ------------------- Receiving --------------------------------
int packetized_tcp_ReceiveRaw(PacketizedProtoHandler_t *pph, uint8_t *buffer, uint32_t length)
{
	int res;
	int sd;
	OS_SYS_ASSERT(0 != pph);

	if ((0 == buffer) && (0 != length))
	{
		return -2;
	}

	sd = (int)(pph->dev);

	res = socket_recv(sd, buffer, length, MSG_WAITALL);
	return (0 < res) ? 0 : -1;
}

int packetized_tcp_ReceiveRawByte(PacketizedProtoHandler_t *pph)
{
	int res;
	uint8_t c;
	OS_SYS_ASSERT(0 != pph);
	res = packetized_tcp_ReceiveRaw(pph, &c, 1);
	return (0 == res) ? c : -1;
}

int packetized_tcp_SkipIncomingBytes(PacketizedProtoHandler_t *pph, uint32_t length)
{
	int res;
	uint32_t i;

	OS_SYS_ASSERT(0 != pph);

#if defined(PACKETIZED_VERBOSE)
		PRINTF("Skipping %u bytes.\r\n", length);
#endif
	for (i = 0; i < length; i++)
	{
		res = packetized_tcp_ReceiveRawByte(pph);
		if (0 == res)
		{
			return res;
		}
	}

	return 0;
}

int packetized_tcp_ReceiveHeader(PacketizedProtoHandler_t *pph, PacketHeader_t *header)
{
	int res;

	res = packetized_tcp_ReceiveRaw(pph, (uint8_t *)header, sizeof(PacketHeader_t));

	if (0 != res)
	{
		return res;
	}

	if (PACKET_START_BYTE == header->start)
	{
		header->payloadLength = little_endian_to_host32(header->payloadLength);
		return 0;
	}

	return -1;
}

int packetized_tcp_ReceivePayload(PacketizedProtoHandler_t *pph, uint8_t *buffer, PacketHeader_t *header)
{
	int res;
	uint32_t crc_incoming;
	uint32_t crc_calculated;

	OS_SYS_ASSERT(0 != pph);
	OS_SYS_ASSERT(0 != header);

	if (0 != header->payloadLength)
	{
		OS_SYS_ASSERT(0 != buffer);
#if defined(PACKETIZED_VERBOSE)
		PRINTF("Receiving Payload %u bytes.\r\n", header->payloadLength);
#endif
		res = packetized_tcp_ReceiveRaw(pph, buffer, header->payloadLength);
		if (0 != res)
		{
			return res;
		}
	}

    if (0 != (header->packetInfo & PACKET_INFO_USE_CRC))
    {
    	crc_incoming = packetized_tcp_ReceiveRawByte(pph) + /** TODO This needs a better implementation. **/
    			       (((uint32_t)packetized_tcp_ReceiveRawByte(pph)) << 8) +
					   (((uint32_t)packetized_tcp_ReceiveRawByte(pph)) << 16) +
					   (((uint32_t)packetized_tcp_ReceiveRawByte(pph)) << 24);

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

    return 0;
}

int packetized_tcp_Receiver(PacketizedProtoHandler_t *pph)
{
	int res;
	PacketHeader_t header;
	uint8_t *buffer;
	OS_SYS_ASSERT(0 != pph);

	res = packetized_tcp_ReceiveHeader(pph, &header);

	if (0 != res)
	{
		return res;
	}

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
			res = packetized_tcp_ReceivePayload(pph, buffer, &header);
			if (0 != res)
			{
				return -1;
			}
#if defined(PACKETIZED_VERBOSE)
			PUTS("packetized_tcp_ReceivePayload() = "); PrintHex(res);
#endif
			if (0 == res)
			{
				// Successfully received the payload, let's do something with it.
				res = packetized_ProcessPayload(pph, &header, buffer);
				if (PACKET_PAYLOAD_PROCESS_FAILURE == res)
				{
					// Operation has failed.
					res = packetized_SendNackError(pph, &header);
					if (0 != res)
					{
						return -1;
					}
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
			} else { /** TODO Currently we cannot reach here, need tho thing about it. **/
				// Receiving payload has failed (e.g. we lost bytes and can't find the end byte).
				res = packetized_SendNackDamaged(pph, &header);
				if (0 != res)
				{
					return res;
				}
				// Perform any cleanup as needed.
				packeticed_CleanupUnprocessed(pph, &header, buffer);
			}

		break;

		case PACKET_HEADER_PROCESS_UNKNOWN:
			// It was a valid packet with a type we don't recognize.
			// Try to read the payload bytes and discard them.
			res = packetized_tcp_SkipIncomingBytes(pph, header.payloadLength + ((0 != (header.packetInfo & PACKET_INFO_USE_CRC)) ? 4 : 0));
			if (0 != res)
			{
				return res;
			}

			// Tell the other side that we don't recognize this packet.
			res = packetized_SendNackUnknown(pph, &header);
			if (0 != res)
			{
				return res;
			}
		break;

		case PACKET_HEADER_PROCESS_ERROR:
			// It was a valid packet that we do recognize, but cannot process it because of some limitation,
			// such as not enough buffer space, etc.
			// Try to read the payload bytes and discard them.
			res = packetized_tcp_SkipIncomingBytes(pph, header.payloadLength + ((0 != (header.packetInfo & PACKET_INFO_USE_CRC)) ? 4 : 0));
			if (0 != res)
			{
				return res;
			}

			// Tell the other side what has just happened.
			res = packetized_SendNackError(pph, &header);
			if (0 != res)
			{
				return res;
			}
			break;

		case PACKET_HEADER_PROCESS_FINISHED:
			// The packet was only a header that some layer has already processed, there is no need to deal with
			// the packet body.
			break;

		case PACKET_HEADER_PROCESS_LOST:
			// The last packet we have sent was possibly damaged or lost.
			// We could try to resent, but it is an application decision, implement something later.
			break;
	}

	return 0;
}

// Recycle the socket as soon as it is closed.
static void dont_linger(int sd)
{
	int res;
	struct linger l;
	l.l_onoff = 1;
	l.l_linger = 0;
	res = setsockopt(sd, SOL_SOCKET, SO_LINGER, &l, sizeof(l));
	PRINTF("setsockopt(sd, SOL_SOCKET, SO_LINGER, {%d, %d}, ..) = %d\r\n", l.l_onoff, l.l_linger, res);
}

static void tweak_keepalive(int sd)
{
	int res;
	int tmp;
	tmp = 1;
	socklen_t ol = sizeof(int);
	res = getsockopt(sd, SOL_SOCKET, SO_KEEPALIVE, &tmp, &ol);
	PRINTF("getsockopt(sd, SOL_SOCKET, SO_KEEPALIVE,..) = %d, val = %d\r\n", res, tmp);
	tmp = 1;
	res = setsockopt(sd, SOL_SOCKET, SO_KEEPALIVE, &tmp, sizeof(int));
	PRINTF("setsockopt(sd, SOL_SOCKET, SO_KEEPALIVE,..) = %d\r\n", res);

	tmp = 600;
	res = setsockopt(sd, IPPROTO_TCP, TCP_KEEPIDLE, &tmp, sizeof(int));
	PRINTF("setsockopt(sd, IPPROTO_TCP, TCP_KEEPIDLE, %d, ..) = %d\r\n", tmp, res);

	tmp = 60;
	res = setsockopt(sd, IPPROTO_TCP, TCP_KEEPINTVL, &tmp, sizeof(int));
	PRINTF("setsockopt(sd, IPPROTO_TCP, TCP_KEEPINTVL, %d, ..) = %d\r\n", tmp, res);

	tmp = 8;
	res = setsockopt(sd, IPPROTO_TCP, TCP_KEEPCNT, &tmp, sizeof(int));
	PRINTF("setsockopt(sd, IPPROTO_TCP, TCP_KEEPCNT, %d, ..) = %d\r\n", tmp, res);
}

void packetized_tcp_ReceiverLoop(PacketizedProtoHandler_t *pph)
{
	struct sockaddr_in address;
	socklen_t addrlen = sizeof(address);
	int res, s, sc;

	s = tcp_server_socket(PACKETIZED_PROTOCOL_TCP_PORT, 1);

	if (0 > s)
	{
		PUTS("packetized_tcp_ReceiverLoop(): Failed to create server socket\r\n");
		return;
	}

	while (1)
	{
		sc = socket_accept(s, (struct sockaddr *)&address, &addrlen, 0);

		if (0 > sc)
		{
			PRINTF("ERROR: socket_accept() returned=%d\r\n", sc);
			continue;
		}
		else
		{
			PRINTF("Accepted socket = %u\r\n", sc);
		}

		dont_linger(sc);
		tweak_keepalive(sc);

		pph->dev = (void *)sc;
		do {
			res = packetized_tcp_Receiver(pph);
		} while (0 == res);

		res = socket_close(sc);
		PRINTF("socket_close() has returned = %d\r\n", res);
	}
}
// --------------------------------------------------------------------------------
int packetized_tcp_InitConnection(PacketizedProtoHandler_t *pph, uint8_t *buffer, uint32_t bufferLength)
{
	OS_SYS_ASSERT(0 != pph);
	OS_SYS_ASSERT(0 != buffer);
	pph->dev = (void *)(-1);
	pph->internalBuffer = buffer;
	pph->internalBufferLength = bufferLength;
	OS_SYS_CREATESEMAPHORE(pph->transmitterLock, 1);
	pph->sendPacket = packetized_tcp_SendPacket_unlocked;
	pph->ioctl = 0;
	return 0;
}

/*
* packetized_datagram.c
*
*  Created on: Oct 17, 2020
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
#include <string.h>
#include <os_sys.h>
#include <printing.h>
#include <packetized.h>
#include <packetized_datagram.h>
#include <calculate_crc.h>
#include <managed_buffers.h>
#include <hires_time.h>
#include <datagram_proto.h>
#include <datagram_proto_interface.h>
#include <datagram_proto_handler.h>
#include <datagram_proto_internal.h>
// ---------------------------------------------------------------------------------------------------------

//
// -------------------------- Wrapping Packetized communication into datagrams. ----------------------------------------------------
// This is an interface between two protocols one wrapping the other.
//

// Wrap a communication packet into a single datagram and send it over Ethernet.
uint16_t WrapSingleDatagram(DatagramHandler_t *dgh, uint8_t *buffer, uint16_t tag, const PacketHeader_t *ph, const uint8_t *payLoad, uint32_t packet_length)
{
	uint32_t crc;
	uint32_t ts;
	datagram_header_t *dh = (datagram_header_t *)(buffer + dgh->ConnectionDetails.payload_offset);
	uint8_t *p = (uint8_t *)(dh + 1);
	memcpy(p, ph, sizeof(PacketHeader_t));
	p += sizeof(PacketHeader_t);
	memcpy(p, payLoad, ph->payloadLength);
	p += ph->payloadLength;

	if (0 != (ph->packetInfo & PACKET_INFO_USE_CRC))
	{
		crc = calculate_crc(payLoad, ph->payloadLength);
		p[0] = (uint8_t)(0xFF & crc);
		p[1] = (uint8_t)(0xFF & (crc >> 8));
		p[2] = (uint8_t)(0xFF & (crc >> 16));
		p[3] = (uint8_t)(0xFF & (crc >> 24));
		p += 4;
	}

	dgh->TransmitterTransactionID++;
	ts = DatagramTimeStampTime();
	CreateDatagramHeaderBE(dh , Datagram_FullPacket, htons(tag), 0, htonl(dgh->TransmitterTransactionID), htonl(ts));
	AdjustDatagramLength(dh, (uint16_t)packet_length);
	// AddLowerLevelHeadersToDatagram(dgh, buffer, packet_length + sizeof(datagram_header_t));

	return (uint16_t)(p - buffer);
}

int SendWrappedSingleDatagram(DatagramHandler_t *dgh, uint16_t tag, const PacketHeader_t *ph, const uint8_t *payLoad, uint32_t packet_length)
{
	int res;
	uint8_t *dg;
	buffer_header_t *mb;
	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
			return DATAGRAM_ERROR_RESOURCE_ALLOCATION;
	}

	dg = mb->buffer;

	uint16_t len = WrapSingleDatagram(dgh, dg, tag, ph, payLoad, packet_length);
	res = DeliverDatagram(dgh, dg, len, dgh->TransmitterTransactionID, 0, DEFAULT_DATAGRAM_DELIVERY_RETRIES);
	ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
	return res;
}
// -----------------------------
uint16_t WrapDataSegment(DatagramHandler_t *dgh, uint8_t dg_type, uint8_t *buffer, uint16_t tag, uint32_t offset, const uint8_t *payload, uint16_t segment_length)
{
	datagram_header_t *dh = (datagram_header_t *)(buffer + dgh->ConnectionDetails.payload_offset);
	uint8_t *p = (uint8_t *)(dh + 1);
//	uint16_t this_dg_payload_length = segment_length;
	uint32_t ts;

	if (0 != segment_length)
	{
		memcpy(p, payload, segment_length);
		p += segment_length;
	}

	ts = DatagramTimeStampTime();
	CreateDatagramHeaderBE(dh, dg_type, htons(tag), htonl(offset), htonl(dgh->SegmentedXmitID), htonl(ts));
	AdjustDatagramLength(dh, segment_length);
	//AddLowerLevelHeadersToDatagram(dgh, buffer, this_dg_payload_length + sizeof(datagram_header_t));
	return (uint16_t)(p - buffer);
}
// -----------------------------------
// #define VISUALIZE_SEGMENT_TRANSMISSIONS
#if defined(VISUALIZE_SEGMENT_TRANSMISSIONS)
static const char indicator[] = { '.', '+', 'x', 'o' };
#endif
// -----------------------------------
// Wrap a communication packet into multiple datagrams and send them over the wire.
// The Segmented start datagram wraps the packet header in its payload.
// The packet payload follows (segments).
// If the packetized protocol requires a CRC it is send as the payload of the Segmented end datagram.
int SendWrappedSegmented_singlepass(DatagramHandler_t *dgh, uint16_t tag, const PacketHeader_t *ph, const uint8_t *payLoad, uint32_t packet_length)
{
	int res;
	uint32_t crc;
	uint8_t crc_bytes[4];
	uint32_t i;
	uint32_t offset;
	uint16_t segment_length;
	uint8_t *dg;
	buffer_header_t *mb;

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return DATAGRAM_ERROR_RESOURCE_ALLOCATION;
	}

	dg = mb->buffer;

	uint16_t len;
	dgh->SegmentedXmitID = ++(dgh->TransmitterTransactionID); // Generate the transaction ID for the segmented transaction.
	// Create the segmented start datagram.
	// Offset is set to the length of the size of the entire packet including header, payload and CRC.
	// Send the packet header in the payload of the 'start' datagram.
	len = WrapDataSegment(dgh, Datagram_SegmentedStart, dg, tag, packet_length, (uint8_t *)ph, sizeof(PacketHeader_t));
	res = DeliverDatagram(dgh, dg, len, dgh->SegmentedXmitID, packet_length, DEFAULT_DATAGRAM_DELIVERY_RETRIES);

	if (0 > res)
	{
		dgh->TransmittingSegmented = false;
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		return res;
	}

	offset = sizeof(PacketHeader_t);

	// Wrap the payload in datagrams and send them over.
	for (i = 0; i < ph->payloadLength; i += dgh->SegmentSize)
	{
		if (!dgh->Connected)
		{
			dgh->TransmittingSegmented = false;
			ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
			return -1;
		}

		segment_length = dgh->SegmentSize;
		if ((i + segment_length) > ph->payloadLength)
		{
			segment_length = ph->payloadLength - i;
		}
		len = WrapDataSegment(dgh, Datagram_Segment, dg, tag, offset, payLoad + i, segment_length);

		res = DeliverDatagram(dgh, dg, len, dgh->SegmentedXmitID, offset, DEFAULT_DATAGRAM_DELIVERY_RETRIES);
		if (0 > res)
		{
			dgh->TransmittingSegmented = false;
			ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
			return res;
		}
		offset += segment_length;
	}

	// If the packet requires a CRC calculate it and send it in the payload of the SegmentedEnd datagram.
	if (0 != (ph->packetInfo & PACKET_INFO_USE_CRC))
	{
		crc = calculate_crc(payLoad, ph->payloadLength);
		// Make sure CRC is always stored little endian.
		crc_bytes[0] = (uint8_t)(0xFF & crc);
		crc_bytes[1] = (uint8_t)(0xFF & (crc >> 8));
		crc_bytes[2] = (uint8_t)(0xFF & (crc >> 16));
		crc_bytes[3] = (uint8_t)(0xFF & (crc >> 24));

		len = WrapDataSegment(dgh, Datagram_SegmentedEnd, dg, tag, offset, crc_bytes, 4);
	}
	else
	{
		len = WrapDataSegment(dgh, Datagram_SegmentedEnd, dg, tag, offset, 0, 0);
	}

	res = DeliverDatagram(dgh, dg, len, dgh->SegmentedXmitID, offset, DEFAULT_DATAGRAM_DELIVERY_RETRIES);
	dgh->TransmittingSegmented = false;
	ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);

	if (0 > res)
	{
		return res;
	}

	return 0;
}

//#define DEBUG_PASS_TIMING
//#define DEBUG_SEGMENT_TIMING

static int CheckAllAck(DatagramHandler_t *dgh, uint32_t length)
{
	uint32_t i;
	for (i = 0; i < length; i += dgh->SegmentSize)
	{
		if (0 == dgh->AckedMap[i / dgh->SegmentSize])
		{
			return DATAGRAM_ERROR_ACK_TIMEOUT;
		}
	}
	return 0;
}

// -----------------------------------
// Wrap a communication packet into multiple datagrams and send them over the wire.
// The Segmented start datagram wraps the packet header in its payload.
// The packet payload follows (segments).
// If the packetized protocol requires a CRC it is send as the payload of the Segmented end datagram.
int SendWrappedSegmented_multipass_with_window(DatagramHandler_t *dgh, uint16_t tag, const PacketHeader_t *ph, const uint8_t *payLoad, uint32_t packet_length)
{
	int res;
	uint32_t crc;
	uint8_t crc_bytes[4];
	uint32_t i, retry;
	uint32_t offset;
	uint16_t segment_length;
	uint8_t *dg;
#if defined(DEBUG_PASS_TIMING)
	uint64_t ht_first = 0;
#endif
	OS_SYS_Time last_xmit_time;
    uint32_t segment_count = 0;
    uint32_t retry_count = 0;
//    uint32_t good_segments;
//	uint32_t newGap = 0;
    PacketHeader_t header;
#if defined(DATAGRAM_TRACK_RETRANSMITS)
	datagram_header_t *dh;
#endif
	buffer_header_t *mb;
	uint16_t len;
	uint32_t sent;

//	uint32_t iteration_cycle_time = 0;
//	uint64_t iteration_start_time, packet_time_0, packet_time_sum;
//	uint32_t packet_time_avg = 0;

	uint64_t packet_time_0;

	uint32_t seg0, ack0, seg_outstanding, acks;

#if defined(VISUALIZE_SEGMENT_TRANSMISSIONS)
	int indicator_ix = 0;
#endif

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return DATAGRAM_ERROR_RESOURCE_ALLOCATION;
	}

	dg = mb->buffer;

	memset(dgh->AckedMap,0, sizeof(dgh->AckedMap));
	dgh->tx_offset0 = sizeof(PacketHeader_t);
	dgh->SegmentedXmitID = ++(dgh->TransmitterTransactionID); // Generate the transaction ID for the segmented transaction.
	// Create the segmented start datagram.
	// Offset is set to the length of the size of the entire packet including header, payload and CRC.
	// Send the packet header in the payload of the 'start' datagram.
	header = *ph;
	header.payloadLength = host_to_little_endian32(header.payloadLength);
	len = WrapDataSegment(dgh, Datagram_SegmentedStart, dg, tag, packet_length, (uint8_t *)&header, sizeof(PacketHeader_t));
	res = DeliverDatagram(dgh, dg, len, dgh->SegmentedXmitID, packet_length, DEFAULT_DATAGRAM_DELIVERY_RETRIES);
	ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);

	if (0 > res)
	{
		dgh->TransmittingSegmented = false;
		return res;
	}

	for (retry = 0; retry < DEFAULT_DATAGRAM_DELIVERY_RETRIES; retry++)
	{

	    seg0 = segment_count + retry_count;
	    ack0 = dgh->segment_ack_count;

		offset = sizeof(PacketHeader_t);
		sent = 0;

		// Wrap the payload in datagrams and send them over.
		for (i = 0; i < ph->payloadLength; i += dgh->SegmentSize)
		{
			if (!dgh->Connected)
			{
				dgh->TransmittingSegmented = false;
				return -1;
			}

			segment_length = dgh->SegmentSize;

			if ((i + segment_length) > ph->payloadLength)
			{
				segment_length = ph->payloadLength - i;
			}

			if (0 == dgh->AckedMap[i / dgh->SegmentSize])
			{
#if defined(VISUALIZE_SEGMENT_TRANSMISSIONS)
				PUTC(indicator[indicator_ix]);
#endif
#if defined(DEBUG_SEGMENT_TIMING)
				ht_last = HiresTime();
#endif

				packet_time_0 = HiresTime();

				mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

				if (0 == mb)
				{
						return DATAGRAM_ERROR_RESOURCE_ALLOCATION;
				}

				dg = mb->buffer;

				len = WrapDataSegment(dgh, Datagram_Segment, dg, tag, offset, payLoad + i, segment_length);


#if defined(DATAGRAM_TRACK_RETRANSMITS)
				dh = (datagram_header_t *)(dg + dgh->ConnectionDetails.payload_offset);
				dh->retransmit_count = (255 >= retry) ? ((uint8_t)retry) : 255;
#endif
				AddLowerLevelHeadersToDatagram(dgh, dg, segment_length + sizeof(datagram_header_t));

				if (0 == retry)
				{
				    segment_count += 1;
				}
				else
				{
				    retry_count += 1;
				}
// ----------------------------------------------------------------------------------
				OS_SYS_RESETSEMAPHORE(dgh->SegmentAckEvent);
                seg_outstanding = ((segment_count + retry_count) - seg0);
                acks = dgh->segment_ack_count - ack0;
                seg_outstanding = (seg_outstanding > acks) ? (seg_outstanding - acks) : 0;
                if (seg_outstanding > dgh->tx_window)
                {
                	res = OS_SYS_GETSEMAPHORE(dgh->SegmentAckEvent, OS_SYS_MS_TO_TICKS(dgh->Rttm.rto)); // ???????????????????????
                	if (OS_SYS_RESULT_OK != res)
                	{
                        ack0 = dgh->segment_ack_count;
                        seg0 = segment_count + retry_count;
                    }
                }
// ----------------------------------------------------------------------------------

				mb->data = mb->buffer;
				mb->data_length = len;
				res = TransmitDatagramMB(dgh, mb);

//                packet_time_sum += (HiresTime() - packet_time_0);


#if defined(DEBUG_PASS_TIMING)
				if (0 == sent)
				{
					ht_first = HiresTime();
				}
#endif
#if defined(DEBUG_SEGMENT_TIMING)
				ht_diff = HiresTime() - ht_last;
				PRINTF("Segment time = %u.%04u\r\n", HIRES_TIME_INT(ht_diff), (uint32_t)((10000 * HIRES_TIME_FRAC(ht_diff)) >> 32));
#endif
				//ht_last = HiresTime();
				last_xmit_time = OS_SYS_GET_TIME_TICKS();
				sent += 1;

				DatagramMicrosecondDelay(dgh->usGap);

				if (0 > res)
				{
					dgh->TransmittingSegmented = false;
					return res;
				}
			}

			offset += segment_length;
		}
		// ----------------------------------------------
#if 0
		// Do the same thing as we do in the console application to adjust the gap.
		if (0 == retry)
		{
			iteration_cycle_time = (uint32_t)HiresToMicroseconds(HiresTime() - iteration_start_time);
			packet_time_avg = (uint32_t)(HiresToMicroseconds(packet_time_sum) / segment_count);
		}
		else if (1 == retry)
		{
			good_segments = segment_count - retry_count;
			if (0 == good_segments)
			{
			    good_segments = 1;
			}

			newGap = 0;
			if (0 == retry_count)
			{
				if (0 != dgh->usGap)
				{
					newGap = (199 * dgh->usGap) / 200;

					if (newGap == dgh->usGap)
					{
						newGap -= 1;
					}

					dgh->usGap = newGap;
				}
			}
			else
			{
				newGap = iteration_cycle_time / good_segments;
				newGap = (newGap > packet_time_avg) ? newGap - packet_time_avg : 0;
			}
			// PRINTF("%s() iteration_cyc_time = %u, packet_time_avg = %u, segment_count = %u, retry_count = %u,  newGap = %u\r\n", __FUNCTION__, iteration_cycle_time, packet_time_avg, segment_count, retry_count, newGap);
			//dgh->usGap = newGap;
		}
#endif
		// ----------------------------------------------

		if (0 == sent)
		{
			break;
		}
#if defined(DEBUG_PASS_TIMING)
		ht_diff = HiresTime() - ht_first;
		PRINTF("Loop Time = %u.%03u\r\n", HIRES_TIME_INT(ht_diff), (uint32_t)((1000 * HIRES_TIME_FRAC(ht_diff)) >> 32));
#endif


		if (0 != sent)
		{
			while (0 != CheckAllAck(dgh, ph->payloadLength))
			{
				//PRINTF("RTO = %u\r\n", dgh->Rttm.rto);
				if ((OS_SYS_GET_TIME_TICKS() - last_xmit_time) > OS_SYS_MS_TO_TICKS(dgh->Rttm.rto))
				{
					break;
				}
				OS_SYS_DELAY(1);
			}
		}
#if defined(VISUALIZE_SEGMENT_TRANSMISSIONS)
		indicator_ix = 0x03 & (indicator_ix + 1);
#endif
	}

#if defined(VISUALIZE_SEGMENT_TRANSMISSIONS)
	PUTS("\r\n");
#endif

	if (0 != sent)
	{
		res = CheckAllAck(dgh, ph->payloadLength);
		if (0 != res)
		{
			return res;
		}
	}

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return DATAGRAM_ERROR_RESOURCE_ALLOCATION;
	}

	dg = mb->buffer;

	// If the packet requires a CRC calculate it and send it in the payload of the SegmentedEnd datagram.
	if (0 != (ph->packetInfo & PACKET_INFO_USE_CRC))
	{
		crc = calculate_crc(payLoad, ph->payloadLength);
		// Make sure CRC is always stored little endian.
		crc_bytes[0] = (uint8_t)(0xFF & crc);
		crc_bytes[1] = (uint8_t)(0xFF & (crc >> 8));
		crc_bytes[2] = (uint8_t)(0xFF & (crc >> 16));
		crc_bytes[3] = (uint8_t)(0xFF & (crc >> 24));

		len = WrapDataSegment(dgh, Datagram_SegmentedEnd, dg, tag, offset, crc_bytes, 4);
	}
	else
	{
		len = WrapDataSegment(dgh, Datagram_SegmentedEnd, dg, tag, offset, 0, 0);
	}

	res = DeliverDatagram(dgh, dg, len, dgh->SegmentedXmitID, offset, DEFAULT_DATAGRAM_DELIVERY_RETRIES);
	dgh->TransmittingSegmented = false;

	ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);

	PRINTF("segment_count = %u retry_count = %u usGap = %u\r\n", segment_count, retry_count, dgh->usGap);

	dgh->segment_count = segment_count;
	dgh->retry_count = retry_count;

	// DatagramAdjustGap(dgh, segment_count, retry_count);

	if (0 > res)
	{
		return res;
	}
#if 0
	if ((0 == dgh->segment_acks_reported) || ((segment_count + retry_count) > dgh->segment_acks_reported))
	{
		dgh->usGap = newGap;
	}
#endif
	return 0;
}
// -----------------------------

// -----------------------------------
// Wrap a communication packet into multiple datagrams and send them over the wire.
// The Segmented start datagram wraps the packet header in its payload.
// The packet payload follows (segments).
// If the packetized protocol requires a CRC it is send as the payload of the Segmented end datagram.
int SendWrappedSegmented_multipass(DatagramHandler_t *dgh, uint16_t tag, const PacketHeader_t *ph, const uint8_t *payLoad, uint32_t packet_length)
{
	int res;
	uint32_t crc;
	uint8_t crc_bytes[4];
	uint32_t i, retry;
	uint32_t offset;
	uint16_t segment_length;
	uint8_t *dg;
#if defined(DEBUG_PASS_TIMING)
	uint64_t ht_first = 0;
#endif
	OS_SYS_Time last_xmit_time;
    uint32_t segment_count = 0;
    uint32_t retry_count = 0;
    uint32_t good_segments;
	uint32_t newGap = 0;
    PacketHeader_t header;
#if defined(DATAGRAM_TRACK_RETRANSMITS)
	datagram_header_t *dh;
#endif
	buffer_header_t *mb;
	uint16_t len;
	uint32_t sent;

	uint32_t iteration_cycle_time = 0;
	uint64_t iteration_start_time, packet_time_0, packet_time_sum;
	uint32_t packet_time_avg = 0;

#if defined(VISUALIZE_SEGMENT_TRANSMISSIONS)
	int indicator_ix = 0;
#endif

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return DATAGRAM_ERROR_RESOURCE_ALLOCATION;
	}

	dg = mb->buffer;

	memset(dgh->AckedMap,0, sizeof(dgh->AckedMap));
	dgh->tx_offset0 = sizeof(PacketHeader_t);
	dgh->SegmentedXmitID = ++(dgh->TransmitterTransactionID); // Generate the transaction ID for the segmented transaction.
	// Create the segmented start datagram.
	// Offset is set to the length of the size of the entire packet including header, payload and CRC.
	// Send the packet header in the payload of the 'start' datagram.
	header = *ph;
	header.payloadLength = host_to_little_endian32(header.payloadLength);
	len = WrapDataSegment(dgh, Datagram_SegmentedStart, dg, tag, packet_length, (uint8_t *)&header, sizeof(PacketHeader_t));
	res = DeliverDatagram(dgh, dg, len, dgh->SegmentedXmitID, packet_length, DEFAULT_DATAGRAM_DELIVERY_RETRIES);
	ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);

	if (0 > res)
	{
		dgh->TransmittingSegmented = false;
		return res;
	}

	for (retry = 0; retry < DEFAULT_DATAGRAM_DELIVERY_RETRIES; retry++)
	{
		iteration_start_time = HiresTime();
		packet_time_sum = 0;
		offset = sizeof(PacketHeader_t);
		sent = 0;

		// Wrap the payload in datagrams and send them over.
		for (i = 0; i < ph->payloadLength; i += dgh->SegmentSize)
		{
			if (!dgh->Connected)
			{
				dgh->TransmittingSegmented = false;
				return -1;
			}

			segment_length = dgh->SegmentSize;

			if ((i + segment_length) > ph->payloadLength)
			{
				segment_length = ph->payloadLength - i;
			}

			if (0 == dgh->AckedMap[i / dgh->SegmentSize])
			{
#if defined(VISUALIZE_SEGMENT_TRANSMISSIONS)
				PUTC(indicator[indicator_ix]);
#endif
#if defined(DEBUG_SEGMENT_TIMING)
				ht_last = HiresTime();
#endif

				packet_time_0 = HiresTime();

				mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

				if (0 == mb)
				{
						return DATAGRAM_ERROR_RESOURCE_ALLOCATION;
				}

				dg = mb->buffer;

				len = WrapDataSegment(dgh, Datagram_Segment, dg, tag, offset, payLoad + i, segment_length);


#if defined(DATAGRAM_TRACK_RETRANSMITS)
				dh = (datagram_header_t *)(dg + dgh->ConnectionDetails.payload_offset);
				dh->retransmit_count = (255 >= retry) ? ((uint8_t)retry) : 255;
#endif
				AddLowerLevelHeadersToDatagram(dgh, dg, segment_length + sizeof(datagram_header_t));

				if (0 == retry)
				{
				    segment_count += 1;
				}
				else
				{
				    retry_count += 1;
				}

				mb->data = mb->buffer;
				mb->data_length = len;
				res = TransmitDatagramMB(dgh, mb);

                packet_time_sum += (HiresTime() - packet_time_0);


#if defined(DEBUG_PASS_TIMING)
				if (0 == sent)
				{
					ht_first = HiresTime();
				}
#endif
#if defined(DEBUG_SEGMENT_TIMING)
				ht_diff = HiresTime() - ht_last;
				PRINTF("Segment time = %u.%04u\r\n", HIRES_TIME_INT(ht_diff), (uint32_t)((10000 * HIRES_TIME_FRAC(ht_diff)) >> 32));
#endif
				//ht_last = HiresTime();
				last_xmit_time = OS_SYS_GET_TIME_TICKS();
				sent += 1;

				DatagramMicrosecondDelay(dgh->usGap);

				if (0 > res)
				{
					dgh->TransmittingSegmented = false;
					return res;
				}
			}

			offset += segment_length;
		}
		// ----------------------------------------------
		// Do the same thing as we do in the console application to adjust the gap.
		if (0 == retry)
		{
			iteration_cycle_time = (uint32_t)HiresToMicroseconds(HiresTime() - iteration_start_time);
			packet_time_avg = (uint32_t)(HiresToMicroseconds(packet_time_sum) / segment_count);
		}
		else if (1 == retry)
		{
			good_segments = segment_count - retry_count;
			if (0 == good_segments)
			{
			    good_segments = 1;
			}

			newGap = 0;
			if (0 == retry_count)
			{
				if (0 != dgh->usGap)
				{
					newGap = (199 * dgh->usGap) / 200;

					if (newGap == dgh->usGap)
					{
						newGap -= 1;
					}

					dgh->usGap = newGap;
				}
			}
			else
			{
				newGap = iteration_cycle_time / good_segments;
				newGap = (newGap > packet_time_avg) ? newGap - packet_time_avg : 0;
			}
			// PRINTF("%s() iteration_cyc_time = %u, packet_time_avg = %u, segment_count = %u, retry_count = %u,  newGap = %u\r\n", __FUNCTION__, iteration_cycle_time, packet_time_avg, segment_count, retry_count, newGap);
			//dgh->usGap = newGap;
		}
		// ----------------------------------------------

		if (0 == sent)
		{
			break;
		}
#if defined(DEBUG_PASS_TIMING)
		ht_diff = HiresTime() - ht_first;
		PRINTF("Loop Time = %u.%03u\r\n", HIRES_TIME_INT(ht_diff), (uint32_t)((1000 * HIRES_TIME_FRAC(ht_diff)) >> 32));
#endif


		if (0 != sent)
		{
			while (0 != CheckAllAck(dgh, ph->payloadLength))
			{
				//PRINTF("RTO = %u\r\n", dgh->Rttm.rto);
				if ((OS_SYS_GET_TIME_TICKS() - last_xmit_time) > OS_SYS_MS_TO_TICKS(dgh->Rttm.rto))
				{
					break;
				}
				OS_SYS_DELAY(1);
			}
		}
#if defined(VISUALIZE_SEGMENT_TRANSMISSIONS)
		indicator_ix = 0x03 & (indicator_ix + 1);
#endif
	}

#if defined(VISUALIZE_SEGMENT_TRANSMISSIONS)
	PUTS("\r\n");
#endif

	if (0 != sent)
	{
		res = CheckAllAck(dgh, ph->payloadLength);
		if (0 != res)
		{
			return res;
		}
	}

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return DATAGRAM_ERROR_RESOURCE_ALLOCATION;
	}

	dg = mb->buffer;

	// If the packet requires a CRC calculate it and send it in the payload of the SegmentedEnd datagram.
	if (0 != (ph->packetInfo & PACKET_INFO_USE_CRC))
	{
		crc = calculate_crc(payLoad, ph->payloadLength);
		// Make sure CRC is always stored little endian.
		crc_bytes[0] = (uint8_t)(0xFF & crc);
		crc_bytes[1] = (uint8_t)(0xFF & (crc >> 8));
		crc_bytes[2] = (uint8_t)(0xFF & (crc >> 16));
		crc_bytes[3] = (uint8_t)(0xFF & (crc >> 24));

		len = WrapDataSegment(dgh, Datagram_SegmentedEnd, dg, tag, offset, crc_bytes, 4);
	}
	else
	{
		len = WrapDataSegment(dgh, Datagram_SegmentedEnd, dg, tag, offset, 0, 0);
	}

	res = DeliverDatagram(dgh, dg, len, dgh->SegmentedXmitID, offset, DEFAULT_DATAGRAM_DELIVERY_RETRIES);
	dgh->TransmittingSegmented = false;

	ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);

	PRINTF("segment_count = %u retry_count = %u usGap = %u\r\n", segment_count, retry_count, dgh->usGap);

	dgh->segment_count = segment_count;
	dgh->retry_count = retry_count;

	// DatagramAdjustGap(dgh, segment_count, retry_count);

	if (0 > res)
	{
		return res;
	}

	if ((0 == dgh->segment_acks_reported) || ((segment_count + retry_count) > dgh->segment_acks_reported))
	{
		dgh->usGap = newGap;
	}

	return 0;
}
// -----------------------------
int SendWrappedPacket(DatagramHandler_t *dgh, const PacketHeader_t *ph, const uint8_t *payLoad, uint16_t tag)
{
	uint32_t total_length;
	unsigned int crc_length = ((0 != (ph->packetInfo & PACKET_INFO_USE_CRC)) ? sizeof(uint32_t) : 0);
	dgh->segment_count = 0;
	dgh->retry_count = 0;
	dgh->segment_ack_count = 0;
	dgh->segment_nak_count = 0;
	dgh->segment_acks_reported = 0;
	// PRINTF("%s(): Header: %p\r\n", __FUNCTION__, ph);
	//PRINTF("Payload length = %d\r\n", ph->payloadLength);
	total_length = sizeof(PacketHeader_t) + ph->payloadLength  + crc_length;
	//PRINTF("Total length = %d\r\n", total_length);
	// if (total_length <= dgh->MaxTxPayload) // **TODO** Would this be better?????
	if (total_length <= dgh->SegmentSize)
	{
		return SendWrappedSingleDatagram(dgh, tag, ph, payLoad, total_length);
	}
	else
	{
#if 1
		// return SendWrappedSegmented_multipass(dgh, tag, ph, payLoad, total_length);

		return SendWrappedSegmented_multipass_with_window(dgh, tag, ph, payLoad, total_length);
#else
		return SendWrappedSegmented_singlepass(dgh, tag, ph, payLoad, total_length);
#endif
	}
}

// ---------------------------------------------------------------------------------------------------------
int packetized_datagram_checkPayload(PacketHeader_t *ph, buffer_header_t *incoming)
{
	uint32_t crc_incoming;
	uint32_t crc_calculated;
	uint32_t total_length;
	uint8_t *payload;

	OS_SYS_ASSERT(0 != ph);
	OS_SYS_ASSERT(0 != incoming);

	total_length = sizeof(PacketHeader_t) + ph->payloadLength + ((0 != (ph->packetInfo & PACKET_INFO_USE_CRC)) ? sizeof(uint32_t) : 0);

	if ((incoming->data_length) < total_length)
	{
#if defined(PACKETIZED_VERBOSE)
		PRINTF("Packet is too short %d < %d\r\n", incoming->data_length, total_length);
#endif
		return -1; // Cannot be a properly formed packet.
	}

	payload = incoming->data + sizeof(PacketHeader_t);

	if (0 != (ph->packetInfo & PACKET_INFO_USE_CRC))
	{
		crc_incoming = 	payload[ph->payloadLength] +
						(((uint32_t)(payload[ph->payloadLength + 1])) << 8) +
						(((uint32_t)(payload[ph->payloadLength + 2])) << 16) +
						(((uint32_t)(payload[ph->payloadLength + 3])) << 24);
		crc_calculated = calculate_crc(payload, ph->payloadLength);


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

// The main loop of processing packetized communication that was transported using datagrams.
//
void packetized_datagram_ReceiverLoop(PacketizedProtoHandler_t *pph)
{
	int done = 0;
	int res;
	packetized_datagram_handler_dev_t *dev;
	PacketHeader_t *ph;
	uint8_t *buffer;
	buffer_header_t *incoming = 0; // Incoming data in a buffer.
	OS_SYS_ASSERT(0 != pph);
	dev = (packetized_datagram_handler_dev_t *)(pph->dev);
	OS_SYS_ASSERT(0 != dev);

	while (!done)
	{
		if (0 != incoming)
		{
#if 0
			if (MANAGED_BUFFER_TAG_POOLED == incoming->tag)
			{
				ReleasePooledBuffer(incoming, OS_SYS_TIMEOUT_NO_WAIT);
			}
			else
			{
				ResetBuffer(incoming);
			}
#else
			Datagram_ReleaseBuffer(&incoming);
#endif
		}

		incoming = DequeueBuffer(&(dev->incoming_queue), OS_SYS_TIMEOUT_FOREVER);

		if (0 != incoming)
		{
			ph = (PacketHeader_t *)(incoming->data);
			ph->payloadLength = little_endian_to_host32(ph->payloadLength);
#if defined(PACKETIZED_VERBOSE)
			packetized_printHeader(ph);
#endif
			res = packetized_ProcessHeader(pph, ph, &buffer);
#if defined(PACKETIZED_VERBOSE)
			PRINTF("packetized_ProcessHeader() = %d\r\n", res);
#endif
			switch(res)
			{
			case PACKET_HEADER_PROCESS_REJECTED:
				// Data that came is not an actual header, treat it as garbage.
				// Not much to do, keep hunting for a packet.......
				break;

			case PACKET_HEADER_PROCESS_PENDING:
				// We already have the payload sitting in some buffer, right after the header.
				if (0 == packetized_datagram_checkPayload(ph, incoming))
				{
					if (buffer == incoming->data)
					{
						// If we have received directly to the application buffer adjust the buffer address,
						// but there is no need to copy.
						buffer = incoming->data + sizeof(PacketHeader_t);
					}
					else
					{
						// Copy payload to the user buffer.
						memcpy(buffer, incoming->data + sizeof(PacketHeader_t), ph->payloadLength);
					}

					// Process the packet.
					res = packetized_ProcessPayload(pph, ph, buffer);

					if (PACKET_PAYLOAD_PROCESS_FAILURE == res)
					{
						// Operation has failed.
						packetized_SendNackError(pph, ph);
					}
					else if (PACKET_PAYLOAD_PROCESS_SUCCESS == res)
					{
						// Packet was processed and acted upon successfully.
						// Nothing was sent over the wire.
						// if (0 != (header.packetInfo & PACKET_INFO_WANTS_ACK))
						if (packetized_WantsAck(ph))
						{
							// If the other party wants it, send a reply header with no payload as an acknowledgment.
							packetized_SendReply(pph, ph, 0, 0);
						}
					}
				}
				else
				{
					// Receiving payload has failed (e.g. we lost bytes and can't find the end byte).
					packetized_SendNackDamaged(pph, ph);
					// Perform any cleanup as needed.
					packeticed_CleanupUnprocessed(pph, ph, buffer);
				}

				break;

			case PACKET_HEADER_PROCESS_UNKNOWN:
				// It was a valid packet with a type we don't recognize.
				// Discard it.
				// Tell the other side that we don't recognize this packet.
				packetized_SendNackUnknown(pph, ph);
				break;

			case PACKET_HEADER_PROCESS_ERROR:
				// It was a valid packet that we do recognize, but cannot process it because of some limitation,
				// such as not enough buffer space, etc.
				// Discard it.
				// Tell the other side what has just happened.
				packetized_SendNackError(pph, ph);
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
		}
	}
}

int packetized_datagram_SendPacket_unlocked(PacketizedProtoHandler_t *pph, const PacketHeader_t *ph, const uint8_t *payLoad)
{
	packetized_datagram_handler_dev_t *dev;
	DatagramHandler_t *dgh;
	OS_SYS_ASSERT(0 != pph);
	OS_SYS_ASSERT(0 != ph);
	OS_SYS_ASSERT((0 != payLoad) || (0 == ph->payloadLength));

	dev = (packetized_datagram_handler_dev_t *)(pph->dev);
	OS_SYS_ASSERT(0 != dev);

	dgh = dev->dgHandler;
	OS_SYS_ASSERT(0 != dgh);

#if defined(PACKETIZED_VERBOSE)
	PRINTF("packetized_datagram_SendPacket_unlocked:\r\n");
	packetized_printHeader(ph);
#endif

	return SendWrappedPacket(dgh, ph, payLoad, 0); // Invent something for tag.
}

int packetized_datagram_ioctl(struct PacketizedProtoHandler *pph, uint32_t request, void *p)
{
	int res;
	packetized_datagram_handler_dev_t *dev;
	DatagramHandler_t *dgh;
	OS_SYS_DECLARE_CRITICAL_STATE();

	OS_SYS_ASSERT(0 != pph);

	dev = (packetized_datagram_handler_dev_t *)(pph->dev);
	OS_SYS_ASSERT(0 != dev);

	dgh = dev->dgHandler;
	OS_SYS_ASSERT(0 != dgh);

	switch(request)
	{
		case PACKETIZED_IOCTL_DATAGRAM_SEND_TIMED_ECHO_REQUEST:
			OS_SYS_GETSEMAPHORE(pph->transmitterLock, OS_SYS_TIMEOUT_FOREVER); // Acquire lock.
				res = SendEchoRequestDatagramWithTimeStamp(dgh);
			OS_SYS_POSTSEMAPHORE(pph->transmitterLock); // Release lock.
			return res;

		case PACKETIZED_IOCTL_DATAGRAM_GET_ECHO_REPLY_DELAY:
			OS_SYS_ASSERT(0 != p);
			*((uint64_t *)p) = GetEchoRelyDatagramDelay(dgh);
			return 0;

		case PACKETIZED_IOCTL_DATAGRAM_GET_RTTM:
			OS_SYS_ASSERT(0 != p);
			OS_SYS_CRITICAL_ENTER();
				*((struct DgRTTMState *)p) = dgh->Rttm;
			OS_SYS_CRITICAL_EXIT();
			return 0;

		default:
			break;
	}
	return -1;
}

int packetized_datagram_InitConnection(PacketizedProtoHandler_t *pph, packetized_datagram_handler_dev_t *dev, DatagramHandler_t *dgh)
{
	OS_SYS_ASSERT(0 != pph);
	OS_SYS_ASSERT(0 != dev);
	OS_SYS_ASSERT(0 != dgh);
	pph->dev = dev;
	dev->dgHandler = dgh;
	dev->pph = pph;
	pph->internalBuffer = dev->internal_buffer;
	pph->internalBufferLength = sizeof(dev->internal_buffer);
	OS_SYS_CREATESEMAPHORE(pph->transmitterLock, 1);
	OS_SYS_CREATE_QUEUE(dev->incoming_queue, dev->queue_items, INCOMING_QUEUE_SIZE);
	RegisterDataConsumer(dgh, dev);
	pph->sendPacket = packetized_datagram_SendPacket_unlocked;
	pph->ioctl = packetized_datagram_ioctl;
	return 0;
}

/*
* datagram_proto.c
*
*  Created on: Oct 12, 2020
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2020-2026.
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

// A Simple Datagram-based Transport Protocol
// It uses datagrams to wrap and transport chunks of data from one system to another.
// Datagrams have their own header that and they could  in theory be transported
// over anything that can send not too small chunks of data.
//
// This implementation uses UDP but in theory they could be sent over e.g. raw Ethernet packets
// it is just more problematic (e.g. Windows does not like raw sockets so the PC software we talk to
// would run into problems).

#include <datagram_proto.h>

#if defined(CONFIG_USE_DATAGRAM_BASED_TRANSPORT)

#include <printing.h>
#include <string.h>
#include <managed_buffers.h>
#include <packetized.h>
#include <packetized_datagram.h>
#include <hires_time.h>
#include <datagram_proto_interface.h>
#include <datagram_proto_handler.h>
#include <datagram_proto_internal.h>

uint16_t datagram_handler_port = DATAGRAM_TRANSPORT_UDP_PORT;

DatagramHandler_t dgHandler;

void PrintRTTM(struct DgRTTMState *pRTTM)
{
	PRINTF("RTTM: SRTT=%6u, RTTVAR=%6u RTO=%6u\r\n", pRTTM->srtt, pRTTM->rtt_var, pRTTM->rto);
}

// This is based on the RTO calculations in TCP.
// See also https://tools.ietf.org/rfc/rfc6298.txt
// Time stamp is passed as big endian (network byte order).
void DatagramProcessTimeStampBE(struct DgRTTMState *pRTTM, uint32_t ts_be)
{
	uint32_t ts = ntohl(ts_be);
	uint32_t now = DatagramTimeStampTime();
	uint32_t g = OS_SYS_TICKS_TO_MS(1); // Clock granularity. -- This is not generally correct. /** TODO **/
	uint32_t  r, d, tmp, rto;

	if ((0 == ts) || (0xFFFFFFFF == ts))
	{
		// Ignore these as they MAY be 'fake' or sent in error.
		return;
	}

	if (now < ts)
	{
		// Ignore this also, the clock may have rolled over (in which case calculations would have been OK)
		// or the sample may be stale from some previous run.
		return;
	}

	r = now - ts;
	r = (0 == r) ? 1 : r;

	// RTTVAR <- (1 - beta) * RTTVAR + beta * |SRTT - R'|
	// SRTT <- (1 - alpha) * SRTT + alpha * R'
	// Where beta = 1/4 and alpha = 1/8
	d = (pRTTM->srtt < r) ? (r - pRTTM->srtt) : (pRTTM->srtt - r);
	pRTTM->rtt_var = ((3 * pRTTM->rtt_var) + d) / 4;
	pRTTM->srtt = ((7 * pRTTM->srtt) + r) / 8;

	// RTO <- SRTT + max (G, K*RTTVAR)
	// Where K = 4
	tmp = 4 * pRTTM->rtt_var;
	rto = pRTTM->srtt + ((g > tmp) ? g : tmp);

	// PRINTF("rto = %u\r\n", rto);
	// Trim the RTO value.
	rto = (rto < DATAGRAM_MIN_RTO) ? DATAGRAM_MIN_RTO : rto;
	rto = (rto > DATAGRAM_MAX_RTO) ? DATAGRAM_MAX_RTO : rto;

	pRTTM->rto = rto;
#if 0
	PrintRTTM(pRTTM);
#endif
}

int RegisterDataConsumer(DatagramHandler_t *dgh, packetized_datagram_handler_dev_t *dev)
{
	dgh->PhDev = dev;
	return 0;
}

void ResetDatagramHandlerState(DatagramHandler_t *dgh)
{
	dgh->TransmittingSegmented = false;
	dgh->ReceivingSegmented = false;
	dgh->TransmitterTransactionID = 0;
	dgh->ReceiverTransactionID = 0;
	dgh->FullPacketLength = 0;
	dgh->FullPacketTransactionRecvID = 0;
	Datagram_ReleaseBuffer(&(dgh->SegmentedMB));
	dgh->SegmentedLength = 0;
	dgh->SegmentedXmitID = 0;
	dgh->SegmentedRecvID = 0;
	dgh->AckTransactionId = ~0;
	dgh->AckOffset = ~0;
	dgh->usGap = 0;
}

#if defined(NETWORK_VERBOSE_DATAGRAM)
const char *DatagramTypeName(uint8_t type)
{
	switch(type)
	{
	case Datagram_Segment: return "Segment";
	case Datagram_SegmentedStart: return "Segment Start";
	case Datagram_SegmentedEnd: return "Segment End";
	case Datagram_FullPacket: return "Full Packet";
	case Datagram_SegmentACK: return "Segment ACK";
	case Datagram_SegmentNACK: return "Segment NACK";
	case Datagram_SegmentedStartACK: return "Segment Start ACK";
	case Datagram_SegmentedStartNACK: return "Segment Start NACK";
	case Datagram_SegmentedEndACK: return "Segment End ACK";
	case Datagram_SegmentedEndNACK: return "Segment End NACK";
	case Datagram_FullPacketACK: return "Full Packet ACK";
	case Datagram_FullPacketNACK: return "Full Packet NACK";
	case Datagram_SystemRequest: return "System Request";
	}
	return "????";
}
#endif

// Parameters are big endian.
void CreateDatagramHeaderBE(datagram_header_t *dh , uint8_t type, uint16_t tag, uint32_t offset, uint32_t transaction_id, uint32_t time_stamp)
{
	dh->type = type;
	dh->retransmit_count = 0;
	dh->tag = tag;
	dh->offset = offset;
	dh->transaction_id = transaction_id;
	dh->length = htons(sizeof(datagram_header_t));
	dh->reserved  = 0; // Setting it to zero (reserved bits for future development).
	dh->header_size = sizeof(datagram_header_t);
	dh->time_stamp = time_stamp;
}

void UpdateDatagramTimeStamp(datagram_header_t *dh)
{
	uint32_t time_stamp = DatagramTimeStampTime();
	dh->time_stamp = time_stamp;
}

void AdjustDatagramLength(datagram_header_t *dh, uint16_t payload_Length)
{
	uint16_t total_length = sizeof(datagram_header_t) + payload_Length;
	dh->length = htons(total_length);
}

static void DataGramSignalAck(DatagramHandler_t *dgh, int notNack, uint32_t transaction_id, uint32_t offset)
{
	if ((dgh->AckTransactionId == transaction_id) && (dgh->AckOffset == offset))
	{
		dgh->LastAckIsNack = !notNack;
		OS_SYS_POSTSEMAPHORE(dgh->AckHappened);
	}
}

uint64_t GetEchoRelyDatagramDelay(DatagramHandler_t *dgh)
{
	uint64_t echoReplyDelay;
	OS_SYS_DECLARE_CRITICAL_STATE();

	OS_SYS_CRITICAL_ENTER();
		echoReplyDelay = dgh->EchoReplyDelay;;
	OS_SYS_CRITICAL_EXIT();

	return echoReplyDelay;
}

static void SetEchoReplyDelay(DatagramHandler_t *dgh, uint64_t echoReplyDelay)
{
	OS_SYS_DECLARE_CRITICAL_STATE();

	OS_SYS_CRITICAL_ENTER();
		dgh->EchoReplyDelay = echoReplyDelay;
	OS_SYS_CRITICAL_EXIT();
}

static int ProcessConnectOptions(DatagramHandler_t *dgh, const uint8_t *buffer, int length)
{
	const datagram_connect_option_t *op = (const datagram_connect_option_t *)buffer;
	uint32_t peer_max_data = 0xFFFFFFFF;
	uint16_t peer_min_payload = 0;
	uint16_t peer_max_payload = dgh->MaxTxPayload;
	uint32_t peer_window_size = 1;

	if (0 >= length)	// It is OK if there are no options.
	{
		return 0;
	}

	while ((const uint8_t *)op < (buffer + length))
	{
		switch(op->option_type)
		{
			case Datagram_Connection_Option_MinSegmentSize:
				peer_min_payload = ntohs(op->option_value[0]);
				PRINTF("Datagram_Connection_Option_MinSegmentSize: %u\r\n", peer_min_payload);
				break;

			case Datagram_Connection_Option_MaxPayloadSize:
				peer_max_payload = ntohs(op->option_value[0]);
				PRINTF("Datagram_Connection_Option_MaxPayloadSize: %u\r\n", peer_max_payload);
				break;

			case Datagram_Connection_Option_MaxDataSize:
				peer_max_data = (((uint32_t)ntohs(op->option_value[0])) << 16) + ntohs(op->option_value[1]);
				PRINTF("Datagram_Connection_Option_MaxDataSize: %u\r\n", peer_max_data);
				break;

			case Datagram_Connection_Option_WindowSize:
				peer_window_size = (((uint32_t)ntohs(op->option_value[0])) << 16) + ntohs(op->option_value[1]);
				PRINTF("Datagram_Connection_Option_WindowSize: %u\r\n", peer_window_size);
				break;

			default:
				break;
		}

		op = (const datagram_connect_option_t *)(((const uint8_t *)(op + 1)) + (op->len * sizeof(uint16_t)));
	}

//	if (peer_max_payload < peer_min_payload)
//	{
//		PUTS("ERROR: MIN Segment Size is larger than the MAX payload.\r\n");
//		return -1;
//	}

	dgh->tx_window = (0 == peer_window_size) ? 1 : peer_window_size;

	if (peer_max_payload < dgh->MaxTxPayload)
	{
		dgh->MaxTxPayload = peer_max_payload;
	}

	if (dgh->MaxTxPayload < DATAGRAM_PROTO_MIN_TX_PAYLOAD_SIZE)
	{
		PUTS("ERROR: MAX Payload size is smaller than our configured minimum payload size.\r\n");
		return -1;
	}

	dgh->SegmentSize = dgh->MaxTxPayload;
	PRINTF("%s(): MaxRxPayload = %u, MaxTxPayload = %u, SegmentSize = %u tx_window = %u\r\n",
			__FUNCTION__, dgh->MaxRxPayload, dgh->MaxTxPayload, dgh->SegmentSize, dgh->tx_window);

	return 0;
}

static void SetDisconnected(DatagramHandler_t *dgh)
{
	dgh->Connected = false;
	Datagram_ReleaseBuffer(&(dgh->SegmentedMB));

	// This is a bad idea since another thread can still be using the Connection details
	// to e.g. send out some segmented stuff, and it can cause problems if the network
	// details disappear on the fly.
	// Just leave this information valid, and let them bail out after checking
	// The Connected field in the handler (which they should do periodically anyway).
	//
	// memset(&(dgh->ConnectionDetails), 0, sizeof(network_packet_info_t));

	dgh->MaxRxPayload = DATAGRAM_PROTO_MAX_RX_PAYLOAD_SIZE;
	dgh->MaxTxPayload = dgh->MaxRxPayload;
	dgh->SegmentSize = DATAGRAM_PROTO_DEFAULT_DATAGRAM_PAYLOAD_SIZE;
}

static void SetConnected(DatagramHandler_t *dgh, network_packet_info_t *np)
{
	uint16_t header_sizes;
	dgh->ConnectionDetails = *np;
	dgh->ConnectionDetails.buffer = 0;
	dgh->ConnectionDetails.length = 0;
	dgh->ConnectionDetails.incoming_mb = 0;

	SetDatagramPayloadOffset(dgh, np);

	header_sizes = (dgh->ConnectionDetails.payload_offset - dgh->ConnectionDetails.net->net_hw_header_size) + sizeof(datagram_header_t);
	dgh->MaxRxPayload = dgh->ConnectionDetails.net->net_mtu - header_sizes;
	dgh->MaxTxPayload = dgh->MaxRxPayload;
	// dgh->SegmentSize = DATAGRAM_PROTO_DEFAULT_DATAGRAM_PAYLOAD_SIZE;
	dgh->SegmentSize = dgh->MaxTxPayload;

	PRINTF("%s(): MaxRxPayload = %u, MaxTxPayload = %u, SegmentSize = %u\r\n", __FUNCTION__, dgh->MaxRxPayload, dgh->MaxTxPayload, dgh->SegmentSize);
	Datagram_ReleaseBuffer(&(dgh->SegmentedMB));

	dgh->ReceiverTransactionID = 0;
	dgh->SegmentedRecvID = 0;
	dgh->FullPacketTransactionRecvID = 0;
	SetEchoReplyDelay(dgh, 0);
	dgh->Rttm.rtt_var = DEFAULT_DATAGRAM_DELIVERY_TIMEOUT_MS / 2;
	dgh->Rttm.srtt = DEFAULT_DATAGRAM_DELIVERY_TIMEOUT_MS;
	dgh->Rttm.rto = DEFAULT_DATAGRAM_DELIVERY_TIMEOUT_MS;
	dgh->usGap = 0;
	dgh->Connected = true;
#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
	{
		PUTS("Connection established:\r\n");
#if defined(NETWORK_ETHERNET_SUPPORTED)
		if (NetIF_Ethernet == np->net->interface_type)
		{
			print_mac_address(dgh->ConnectionDetails.peer_mac.bytes, "Peer");
			print_mac_address(dgh->ConnectionDetails.our_mac.bytes, "Our");
		}
#endif
		print_ip_address(dgh->ConnectionDetails.peer_ip, "Peer");
		print_ip_address(dgh->ConnectionDetails.our_ip, "Our");
		PRINTF("Peer port number: %d our port number: %d\r\n", dgh->ConnectionDetails.peer_port, dgh->ConnectionDetails.our_port);
	}
#endif
}

static void DgDumpRecvMap(const DatagramHandler_t *dgh)
{
	uint8_t i;
	for (i = 0; i < DATAGRAM_RECVMAP_ENTRIES; i++)
	{
		if (0 != dgh->RecvMap[i].length)
		{
			PRINTF("map[%u] = (0x%08x, 0x%08x)\r\n", i, ntohl(dgh->RecvMap[i].offset), ntohl(dgh->RecvMap[i].length));
		}
	}
}

static void DgRecordReceived(DatagramHandler_t *dgh, uint32_t offs, uint32_t payloadLength)
{
	if ((dgh->rx_offset + dgh->rx_length) == offs)
	{
		dgh->rx_length += payloadLength;
	}
	else
	{
		if (0 != dgh->rx_length)
	    {
			dgh->RecvMap[dgh->recv_map_index].offset = htonl(dgh->rx_offset);
			dgh->RecvMap[dgh->recv_map_index].length = htonl(dgh->rx_length);
			dgh->recv_map_index = (1 + dgh->recv_map_index) % (DATAGRAM_RECVMAP_ENTRIES);
	    }

		dgh->rx_offset = offs;
		dgh->rx_length = payloadLength;
	}

	// PRINTF("rx_offset = 0x%08x rx_length = %u\r\n", dgh->rx_offset, dgh->rx_length);
}

static int datagram_AddConnectOptions(DatagramHandler_t *dgh, network_packet_info_t *details, datagram_header_t *dh);

int ProcessDataGram(DatagramHandler_t *dgh, network_packet_info_t *np, datagram_header_t *dh, int length, uint8_t *output, int output_length)
{
	uint32_t transactionID = ntohl(dh->transaction_id);
	uint32_t offs = ntohl(dh->offset);
	uint8_t ackType;
	int payloadLength;
	uint8_t *payload = (uint8_t *)(dh + 1);
	buffer_header_t *user_mb;

	NetStats.datagram_rx++;
#if defined(NETWORK_VERBOSE_DATAGRAM)
	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
	{
		PRINTF("Datagram : type=0x%02x (%s), tag = 0x%04x, length = 0x%04x, offset = 0x%08x transaction_id = 0x%08x reties = %d\r\n",
				dh->type, DatagramTypeName(dh->type), ntohs(dh->tag), ntohs(dh->length), offs, transactionID, dh->retransmit_count);
	}
#endif

	if (length < sizeof(datagram_header_t))
	{
#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
		{
			PRINTF("Malformed datagram, smaller than a header, length = %d\r\n", length);
		}
#endif
		// Malformed datagram.
		return -1;
	}

	if (length < ntohs(dh->length))
	{
#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
		{
			PRINTF("Malformed datagram, smaller than the length field in the header, length = %d dh->length = %d\r\n", length, ntohs(dh->length));
		}
#endif
		// Malformed datagram.
		return -1;
	}

	length = ntohs(dh->length);

	payloadLength = length - sizeof(datagram_header_t);

	if ((Datagram_SystemRequest == dh->type) && (DataGram_System_Request_Tag_DiscoveryRequest == ntohs(dh->tag)))
	{
#if defined(NETWORK_VERBOSE_DATAGRAM)
		//if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
		//{
			PUTS("DataGram: DiscoveryRequest\r\n");
		//}
#endif
		CreateDatagramHeaderBE((datagram_header_t *)output, Datagram_SystemRequest, htons(DataGram_System_Request_Tag_DiscoveryReply), htonl(Datagram_Discovery_Role_Device), dh->transaction_id, dh->time_stamp);
		return sizeof(datagram_header_t);
	}

	if (!dgh->Connected)
	{
		if (Datagram_SystemRequest == dh->type)
		{
			switch(ntohs(dh->tag))
			{
			    case DataGram_System_Request_Tag_DiscoveryReply:
#if defined(NETWORK_VERBOSE)
			    	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			    	{
			    		PUTS("DataGram: DiscoveryReply\r\n");
			    	}
#endif
					//CreateDatagramHeaderBE((datagram_header_t *)output, Datagram_SystemRequest, htons(DataGram_System_Request_Tag_ConnectRequest), dh->offset, dh->transaction_id);
					//return sizeof(datagram_header_t);

			    	// s.SendTo(new DatagramHeader(DatagramType.SystemRequest, DatagramHeader.System_Request_Tag_ConnectRequest, dh.TransactionID, 0).Binary, RemoteEP);
			    	break;

			    case DataGram_System_Request_Tag_ConnectRequest:
#if defined(NETWORK_VERBOSE)
			    	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			    	{
			    		PUTS("DataGram: ConnectRequest[NC]\r\n");
			    	}
#endif
			    	SetConnected(dgh , np);

#if defined(NETWORK_VERBOSE)
			    	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			    	{
			    		PRINTF("DataGram: Size of headers = %d\r\n", dgh->ConnectionDetails.payload_offset);
			    	}
#endif
			    	if (0 == ProcessConnectOptions(dgh, payload, payloadLength))
			    	{
			    		CreateDatagramHeaderBE((datagram_header_t *)output, Datagram_SystemRequest, htons(DataGram_System_Request_Tag_ConnectAccept), dh->offset, dh->transaction_id, dh->time_stamp);
			    		return sizeof(datagram_header_t) + datagram_AddConnectOptions(dgh, np, (datagram_header_t *)output);
			    	}
			    	else
			    	{
			    		SetDisconnected(dgh);
			    		CreateDatagramHeaderBE((datagram_header_t *)output, Datagram_SystemRequest, htons(DataGram_System_Request_Tag_ConnectReject), dh->offset, dh->transaction_id, dh->time_stamp);
			    		return sizeof(datagram_header_t);
			    	}
			    	break;

			    case DataGram_System_Request_Tag_ConnectAccept:
#if defined(NETWORK_VERBOSE)
			    	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			    	{
			    		PUTS("DataGram: ConnectAccept[NC]\r\n");
			    	}
#endif
		    		SetConnected(dgh , np);

			    	if (0 == ProcessConnectOptions(dgh, payload, payloadLength))
			    	{
			    		// Perhaps send an echo request here???
			    	}
			    	else
			    	{
						SetDisconnected(dgh);
						CreateDatagramHeaderBE((datagram_header_t *)output, Datagram_SystemRequest, htons(DataGram_System_Request_Tag_DisconnectRequest), 0, dh->transaction_id, dh->time_stamp);
						return sizeof(datagram_header_t);
			    	}
			    	break;

			    case DataGram_System_Request_Tag_ConnectReject:
#if defined(NETWORK_VERBOSE)
			    	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			    	{
			    		PUTS("DataGram: ConnectReject[NC]\r\n");
			    	}
#endif
			    	break;

			    case DataGram_System_Request_Tag_DisconnectRequest:
#if defined(NETWORK_VERBOSE)
			    	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			    	{
			    		PUTS("DataGram: DisconnectRequest[NC]\r\n");
			    	}
#endif
			    	// We are not even connected, so we cannot disconnect.
					CreateDatagramHeaderBE((datagram_header_t *)output, Datagram_SystemRequest, htons(DataGram_System_Request_Tag_DisconnectReject), dh->offset, dh->transaction_id, dh->time_stamp);
					return sizeof(datagram_header_t);

			    default:
			    	return 0;

			}
			// return 0;
		}
#if defined(NETWORK_VERBOSE)
			    	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			    	{
			    		PUTS("DataGram: Something we are not supposed to be getting when not connected. Telling the peer to disconnect.\r\n");
			    	}
#endif
    	// The peer may think we are connected and sending us datagrams that only apply while connected.
		// Tell it to disconnect.
		CreateDatagramHeaderBE((datagram_header_t *)output, Datagram_SystemRequest, htons(DataGram_System_Request_Tag_DisconnectRequest), 0, dh->transaction_id, dh->time_stamp);
		return sizeof(datagram_header_t);
	}

	switch(dh->type)
	{
		case Datagram_Segment:
#if defined(NETWORK_VERBOSE)
			if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			{
				PRINTF("DataGram: Data segment, payload = %d bytes.\r\n", payloadLength);
			}
#endif
            if (transactionID != dgh->SegmentedRecvID)
            {
            	// Wrong Transaction.
        		CreateDatagramHeaderBE((datagram_header_t *)output, Datagram_SegmentNACK, dh->tag, dh->offset, dh->transaction_id, dh->time_stamp);
        		return sizeof(datagram_header_t);
            }

            if (dgh->ReceivingSegmented && (0 != dgh->SegmentedMB) && ((offs + payloadLength) <= dgh->SegmentedLength))
            {
                 // Acknowledge the packet and copy its contents to the user buffer.
                 ackType = Datagram_SegmentACK;
			     dgh->segment_acks_sent++;

                 if (0 < payloadLength)
                 {
                	 DgRecordReceived(dgh, offs, payloadLength);
                	 MEMCPY(dgh->SegmentedMB->data + offs, payload, payloadLength);
                 }
            }
            else
            {
                 // Cannot process packet, we are not in the middle of receiving or buffer overrun.
                 ackType = Datagram_SegmentNACK;
                 dgh->ReceivingSegmented = false;
                 // ReleaseSegmentedBuffer(dgh);
            }

			CreateDatagramHeaderBE((datagram_header_t *)output, ackType, dh->tag, dh->offset, dh->transaction_id, dh->time_stamp);
			return sizeof(datagram_header_t);
			break;

		case Datagram_SegmentedStart:
#if defined(NETWORK_VERBOSE)
			if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			{
				PRINTF("DataGram: Segmented data start, payload = %d bytes.\r\n", payloadLength);
				PRINTF("dgh->ReceiverTransactionID = 0x%08x, transactionID = 0x%08x\r\n", dgh->ReceiverTransactionID, transactionID);
			}
#endif
			if (transactionID < dgh->ReceiverTransactionID)
			{
				return -1; // Stale datagram.
			}

			if (dgh->ReceiverTransactionID == transactionID)
			{
				if (dgh->ReceivingSegmented && (dgh->SegmentedRecvID == transactionID) && (0 != dgh->SegmentedMB) && (dgh->SegmentedLength == offs))
			    {
					// We have already processed this transaction, the ACK must have been lost, resend it.
			        ackType = Datagram_SegmentedStartACK;
			    }
			    else
			    {
			         // Packet with a duplicate Transaction ID that does not match what we have processed before.
			          // If it is a retransmission we have rejected it before.
			          // Send another NACK.
			    	ackType = Datagram_SegmentedStartNACK;
			     }
				CreateDatagramHeaderBE((datagram_header_t *)output, ackType, dh->tag, dh->offset, dh->transaction_id, dh->time_stamp);
			    return sizeof(datagram_header_t);
			 }

            dgh->ReceiverTransactionID = transactionID;
            dgh->SegmentedLength = (int32_t)(ntohl(dh->offset));

            if (0 != dgh->SegmentedMB)
            {
            	Datagram_ReleaseBuffer(&(dgh->SegmentedMB));
            }

            if (dgh->SegmentedLength >= payloadLength)
            {
            	dgh->SegmentedMB = GetDatagramPayloadBuffer(dgh, ntohs(dh->tag), dgh->SegmentedLength);
            }

            // PRINTF("SegmentedMB = %p SegmentedLength = %d busy=%d\r\n", dgHandler.SegmentedMB, dgHandler.SegmentedLength, big_buffer_header.busy);

            if ((0 == dgh->SegmentedMB) || (dgh->SegmentedLength < payloadLength))
            {
            	dgh->SegmentedLength = 0;
            	dgh->SegmentedRecvID = 0;
            	dgh->ReceivingSegmented = false;
            	ackType = Datagram_SegmentedStartNACK;
            }
            else
            {
            	dgh->rx_start_time = HiresTime();
            	dgh->SegmentedRecvID = transactionID;
            	dgh->ReceivingSegmented = true;
            	ackType = Datagram_SegmentedStartACK;

            	dgh->rx_offset = 0;
            	dgh->rx_length = 0;
            	dgh->recv_map_index = 0;
            	memset(dgh->RecvMap, 0, sizeof(dgh->RecvMap));
		        dgh->segment_acks_sent = 0;

            	if (0 < payloadLength)
            	{
            		DgRecordReceived(dgh, 0, payloadLength);
            		MEMCPY(dgh->SegmentedMB->data, payload, payloadLength);
            	}
            }

			CreateDatagramHeaderBE((datagram_header_t *)output, ackType, dh->tag, dh->offset, dh->transaction_id, dh->time_stamp);
			return sizeof(datagram_header_t);
			break;

		case Datagram_SegmentedEnd:
#if defined(NETWORK_VERBOSE)
			if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			{
				PRINTF("DataGram: Segmented data end, payload = %d bytes.\r\n", payloadLength);
			}
#endif
            if (transactionID != dgh->SegmentedRecvID)
            {
            	// Wrong Transaction.
        		CreateDatagramHeaderBE((datagram_header_t *)output, Datagram_SegmentedEndNACK, dh->tag, dh->offset, dh->transaction_id, dh->time_stamp);
        		return sizeof(datagram_header_t);
            }

            if ((offs + payloadLength) > dgh->SegmentedLength)
            {
            	// This packet is too long, send a NACK.
                ackType = Datagram_SegmentedEndNACK;
            }
            else
            {
                ackType = Datagram_SegmentedEndACK;

                if (dgh->ReceivingSegmented && (0 != dgh->SegmentedMB))
                {
                	if (0 < payloadLength)
                	{
                		DgRecordReceived(dgh, offs, payloadLength);

                		if (0 != dgh->rx_length)
                	    {
                			dgh->RecvMap[dgh->recv_map_index].offset = htonl(dgh->rx_offset);
                			dgh->RecvMap[dgh->recv_map_index].length = htonl(dgh->rx_length);
                			dgh->recv_map_index = (1 + dgh->recv_map_index) % (DATAGRAM_RECVMAP_ENTRIES);
                	    }

                		// Copy packet contents to the user buffer.
                	    MEMCPY(dgh->SegmentedMB->data + offs, payload, payloadLength);
                	}
#if 0
                	PUTS("Received Map:\r\n");
                	HEXDUMP(dgh->RecvMap, sizeof(dgh->RecvMap));
        			DgDumpRecvMap(dgh);
#endif

                	dgh->SegmentedMB->data_length = offs + payloadLength;

                	dgh->dt_rx = HiresTime() - dgh->rx_start_time;
#if 0
                	PRINTF("dt_rx = %u.%03u ms\r\n", HIRES_TIME_INT(dgh->dt_rx), (uint32_t)((1000 * HIRES_TIME_FRAC(dgh->dt_rx)) >> 32));
#endif
                	if (0 == Datagram_DispatchReceivedBuffer(dgh, ntohs(dh->tag), dgh->SegmentedMB))
                	{
                		dgh->SegmentedMB = 0;
                	}
                	else
                	{
                		// What shall we do if the dispatch fails? **TODO**
                		return -1;
                	}
                }
            }

            dgh->ReceivingSegmented = false;
			CreateDatagramHeaderBE((datagram_header_t *)output, ackType, dh->tag, dh->offset, dh->transaction_id, dh->time_stamp);
			if (Datagram_SegmentedEndACK == ackType)
			{
				*(uint32_t *)(output + sizeof(datagram_header_t)) = htonl(dgh->segment_acks_sent);
                AdjustDatagramLength((datagram_header_t *)output, 4);
                return sizeof(datagram_header_t) + 4;
			}
			return sizeof(datagram_header_t);
			break;

		case Datagram_FullPacket:
#if defined(NETWORK_VERBOSE)
			if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			{
				PRINTF("DataGram: Full packet, payload = %d bytes.\r\n", payloadLength);
			}
#endif
			if (transactionID < dgh->ReceiverTransactionID)
			{
				return -1; // Stale datagram.
			}

			if (dgh->ReceiverTransactionID == transactionID)
			{
				if ((dgh->FullPacketLength == length) && (dgh->FullPacketTransactionRecvID == transactionID))
			    {
					// We have already processed this transaction, the ACK must have been lost, resend it.
			        ackType = Datagram_FullPacketACK;
			    }
			    else
			    {
			         // Packet with a duplicate Transaction ID that does not match what we have processed before.
			          // If it is a retransmission we have rejected it before.
			          // Send another NACK.
			    	ackType = Datagram_FullPacketNACK;
			     }
				CreateDatagramHeaderBE((datagram_header_t *)output, ackType, dh->tag, dh->offset, dh->transaction_id, dh->time_stamp);
			    return sizeof(datagram_header_t);
			 }

            dgh->ReceiverTransactionID = transactionID;

            if (payloadLength > 0)
            {
            	user_mb = GetDatagramPayloadBuffer(dgh, ntohs(dh->tag), payloadLength);

                if (0 != user_mb)
                {
                	ackType = Datagram_FullPacketACK;
                    MEMCPY(user_mb->data, payload, payloadLength);
                    dgh->FullPacketLength = length;
                    dgh->FullPacketTransactionRecvID = transactionID;

                	user_mb->data_length = payloadLength;

                	if (0 == Datagram_DispatchReceivedBuffer(dgh, ntohs(dh->tag), user_mb))
                	{
                		user_mb = 0;
                	}
                	else
                	{
                		Datagram_ReleaseBuffer(&user_mb);
                		return -1;	// If we failed to dispatch the packet don't ACK it, it is technically lost.
                	}
                }
                else
                {
                    // We could not process the packet (could not get a buffer for it).
                    ackType = Datagram_FullPacketNACK;
                    dgh->FullPacketLength = 0;
                    dgh->FullPacketTransactionRecvID = 0;
                }
            }
            else
            {
                // There was no content, but the packet has arrived.
                // Acknowledge it. In reality this should never happen.
            	ackType = Datagram_FullPacketACK;
                dgh->FullPacketLength = length;
                dgh->FullPacketTransactionRecvID = transactionID;

            }

            CreateDatagramHeaderBE((datagram_header_t *)output , ackType, dh->tag, dh->offset, dh->transaction_id, dh->time_stamp);
            return sizeof(datagram_header_t);
			break;

		case Datagram_SegmentACK:
			if (transactionID == dgh->SegmentedXmitID)
			{
				int ix = (offs - dgh->tx_offset0) / dgh->SegmentSize;
				// PRINTF("ix = %d\r\n", ix);
				if (ix < sizeof(dgh->AckedMap))
				{
					dgh->AckedMap[ix] = 1;
					dgh->segment_ack_count++;
				}
				dgh->tx_lastack_time = DatagramTimeStampTime();
				DatagramProcessTimeStampBE(&(dgh->Rttm), dh->time_stamp);
				DataGramSignalAck(dgh, 1, transactionID, offs);
				OS_SYS_POSTSEMAPHORE(dgh->SegmentAckEvent);
			}
			break;

		case Datagram_SegmentNACK:
			if (transactionID == dgh->SegmentedXmitID)
			{
				dgh->tx_lastack_time = DatagramTimeStampTime();
				dgh->TransmittingSegmented = false;
				DataGramSignalAck(dgh, 0, transactionID, offs);
				dgh->segment_nak_count++;
			}
			break;

		case Datagram_SegmentedStartACK:
			if (transactionID == dgh->SegmentedXmitID)
			{
				dgh->tx_lastack_time = DatagramTimeStampTime();
				dgh->TransmittingSegmented = true;
				DatagramProcessTimeStampBE(&(dgh->Rttm), dh->time_stamp);
				DataGramSignalAck(dgh, 1, transactionID, offs);
			}
			break;

		case Datagram_SegmentedStartNACK:
			if (transactionID == dgh->SegmentedXmitID)
			{
					dgh->tx_lastack_time = DatagramTimeStampTime();
					dgh->TransmittingSegmented = false;
					DataGramSignalAck(dgh, 0, transactionID, offs);
			}
			break;

		case Datagram_SegmentedEndACK:
			if (transactionID == dgh->SegmentedXmitID)
			{
					dgh->tx_lastack_time = DatagramTimeStampTime();
					dgh->TransmittingSegmented = false;
					DatagramProcessTimeStampBE(&(dgh->Rttm), dh->time_stamp);
					if (payloadLength >= 4)
					{
						dgh->segment_acks_reported = ntohl(*(uint32_t *)payload);
					}
					else
					{
						dgh->segment_acks_reported = 0;
					}
					DataGramSignalAck(dgh, 1, transactionID, offs);
			}
			break;

		case Datagram_SegmentedEndNACK:
			if (transactionID == dgh->SegmentedXmitID)
			{
					dgh->tx_lastack_time = DatagramTimeStampTime();
					dgh->TransmittingSegmented = false;
					DataGramSignalAck(dgh, 0, transactionID, offs);
			}
			break;

		case Datagram_FullPacketACK:
			if (transactionID == dgh->TransmitterTransactionID)
			{
				dgh->tx_lastack_time = DatagramTimeStampTime();
				DatagramProcessTimeStampBE(&(dgh->Rttm), dh->time_stamp);
				DataGramSignalAck(dgh, 1, transactionID, offs);
			}
			break;

		case Datagram_FullPacketNACK:
			if (transactionID == dgh->TransmitterTransactionID)
			{
				dgh->tx_lastack_time = DatagramTimeStampTime();
				DataGramSignalAck(dgh, 0, transactionID, offs);
			}
			break;

		case Datagram_SystemRequest:
            switch(ntohs(dh->tag))
            {

                case DataGram_System_Request_Tag_EchoRequest:
#if defined(NETWORK_VERBOSE)
                	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
                	{
                		PUTS("DataGram: Echo Request.\r\n");
                	}
#endif
                    if (payloadLength > 0)
                    {
                    	MEMCPY(output + sizeof(datagram_header_t), payload, payloadLength);
                    }
                    CreateDatagramHeaderBE((datagram_header_t *)output , dh->type, htons(DataGram_System_Request_Tag_EchoReply), dh->offset, dh->transaction_id, dh->time_stamp);
                    AdjustDatagramLength((datagram_header_t *)output, payloadLength);
                    return sizeof(datagram_header_t) + payloadLength;
                    break;

                case DataGram_System_Request_Tag_EchoReply:
                	DatagramProcessTimeStampBE(&(dgh->Rttm), dh->time_stamp);
#if defined(NETWORK_VERBOSE)
                	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
                	{
                		PUTS("DataGram: Echo Reply.\r\n");
                	}
#endif
                	if (('t' == payload[0]) && ('i' == payload[1]) && ('m' == payload[2]) && ('e' == payload[3]))
                	{
#if 0
                		uint32_t now = OS_SYS_GET_TIME_TICKS();
                		uint32_t sent_time_ms = payload[4] + (0x100 * payload[5]) + (0x10000 * payload[6]) + (0x1000000 * payload[7]);
                		dgh->EchoReplyDelay = OS_SYS_TICKS_TO_MS(now) - sent_time_ms;
#else
                		uint64_t now = HiresTime();
                		uint64_t sent_time;
                		MEMCPY(&sent_time, payload + 4, sizeof(sent_time)); // Memcpy(), not type cast, because payload may be unaligned here.
                		SetEchoReplyDelay(&dgHandler, now - sent_time);
                		// dgh->EchoReplyDelay = now - sent_time;
                		// DatagramCalculateRtt(dgh);
#endif
                	}
                    return 0;

                case DataGram_System_Request_Tag_ResetRequest:
#if defined(NETWORK_VERBOSE)
                	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
                	{
                		PUTS("DataGram: Reset Request.\r\n");
                	}
#endif
                	ResetDatagramHandlerState(dgh);
                	CreateDatagramHeaderBE((datagram_header_t *)output , dh->type, htons(DataGram_System_Request_Tag_ResetNotification), dh->offset, dh->transaction_id, dh->time_stamp);
                	return sizeof(datagram_header_t);
                    break;

                case DataGram_System_Request_Tag_ResetNotification:
                	dgh->ReceiverTransactionID = 0;
#if defined(NETWORK_VERBOSE)
                	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
                	{
                		PUTS("DataGram: Reset Notification.\r\n");
                	}
#endif
                    break;

			    case DataGram_System_Request_Tag_ConnectRequest:
#if defined(NETWORK_VERBOSE)
			    	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			    	{
			    		PUTS("DataGram: ConnectRequest[C]\r\n");
			    	}
#endif
			    	// We are connected here, if the peer is the same just accept the connect request, otherwise reject it.
			    	if (IP_EQ(dgh->ConnectionDetails.peer_ip, np->peer_ip) && (dgh->ConnectionDetails.peer_port == np->peer_port))
			    	{
#if defined(NETWORK_VERBOSE)
			    	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			    	{
			    		PUTS("DataGram: Accept\r\n");
			    	}
#endif
						CreateDatagramHeaderBE((datagram_header_t *)output, Datagram_SystemRequest, htons(DataGram_System_Request_Tag_ConnectAccept), dh->offset, dh->transaction_id, dh->time_stamp);
			    	}
			    	else
			    	{
#if defined(NETWORK_VERBOSE)
			    	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			    	{
			    		PUTS("DataGram: Reject\r\n");
			    	}
#endif
			    		CreateDatagramHeaderBE((datagram_header_t *)output, Datagram_SystemRequest, htons(DataGram_System_Request_Tag_ConnectReject), dh->offset, dh->transaction_id, dh->time_stamp);
			    	}
					return sizeof(datagram_header_t);

			    case DataGram_System_Request_Tag_DisconnectRequest:
#if defined(NETWORK_VERBOSE)
			    	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
			    	{
			    		PUTS("DataGram: DisconnectRequest[C]\r\n");
			    	}
#endif
			    	SetDisconnected(dgh);
					CreateDatagramHeaderBE((datagram_header_t *)output, Datagram_SystemRequest, htons(DataGram_System_Request_Tag_DisconnectAccept), dh->offset, dh->transaction_id, dh->time_stamp);
					return sizeof(datagram_header_t);

                default:
#if defined(NETWORK_VERBOSE)
                	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
                	{
                		PUTS("DataGram: Unrecognized system request.\r\n");
                	}
#endif
                    break;
            }
			break;

		default:
#if defined(NETWORK_VERBOSE)
			if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
            {
				PUTS("DataGram: Unrecognized datagram.\r\n");
            }
#endif
		break;
	}

	return 0;
}
// -----------------------------------------
#if 0
// This is just a debugging helper function.
int ProcessDataGram(DatagramHandler_t *dgh, network_packet_info_t *np, datagram_header_t *dh, int length, uint8_t *output, int output_length)
{
	int res = ProcessDataGram_I(dgh, np, dh, length, output, output_length);
	if (res > 0)
	{
#if defined(NETWORK_VERBOSE_DATAGRAM)
		if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
		{
			dh = (datagram_header_t *)output;
			PRINTF("Datagram OUT: type=0x%02x (%s), tag = 0x%04x, length = 0x%04x, offset = 0x%08x transaction_id = 0x%08x reties = %d\r\n",
				dh->type, DatagramTypeName(dh->type), ntohs(dh->tag), ntohs(dh->length), ntohl(dh->offset), ntohl(dh->transaction_id), dh->retransmit_count);
		}
#endif
	}
	return res;
}
#endif
// ---------------------------------------------------------------------------------------------------------------------------------
int SendEchoRequestDatagramWithTimeStamp(DatagramHandler_t *dgh)
{
	uint8_t *buffer;
	datagram_header_t *dh;
	uint8_t *p;
	buffer_header_t *mb;
	int packet_length;
	uint32_t ts;

	OS_SYS_ASSERT(0 != dgh);

	if (!dgh->Connected)
	{
		return -1;
	}

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return -1;
	}

	buffer = mb->buffer;
	mb->data = mb->buffer;
	dh = (datagram_header_t *)(buffer + dgh->ConnectionDetails.payload_offset);
	p = (uint8_t *)(dh + 1);

	p[0] = 't';
	p[1] = 'i';
	p[2] = 'm';
	p[3] = 'e';

	packet_length = 12;
	uint64_t ht = HiresTime();
	MEMCPY(p + 4, &ht, sizeof(ht)); // Memcpy(), not type cast, because p may be unaligned here.

	p += packet_length;
	ts = DatagramTimeStampTime();
	CreateDatagramHeaderBE(dh , Datagram_SystemRequest, htons(DataGram_System_Request_Tag_EchoRequest), 0, htonl(0xFFFFFFFF), htonl(ts));
	AdjustDatagramLength(dh, (uint16_t)packet_length);
	AddLowerLevelHeadersToDatagram(dgh, buffer, packet_length + sizeof(datagram_header_t));
	mb->data_length = p - buffer;
	return TransmitDatagramMB(dgh, mb);
}


// ---------------------------------------------------------------------------------------------------------------------------------
static int datagram_AddConnectOptions(DatagramHandler_t *dgh, network_packet_info_t *details, datagram_header_t *dh)
{
	uint16_t len;
	uint8_t *buffer = (uint8_t *)(dh + 1);
	datagram_connect_option_t *op;
	uint32_t rx_window_size;
	uint16_t tmp;

	op = (datagram_connect_option_t *)buffer;
	op->len = 1;
	op->option_type = Datagram_Connection_Option_MinSegmentSize;
	op->option_value[0] = htons(DATAGRAM_PROTO_MIN_TX_PAYLOAD_SIZE);
	buffer += 4;

	op = (datagram_connect_option_t *)buffer;
	op->len = 1;
	op->option_type = Datagram_Connection_Option_MaxPayloadSize;
	op->option_value[0] = htons(dgh->MaxRxPayload);
	buffer += 4;

	op = (datagram_connect_option_t *)buffer;
	op->len = 2;
	op->option_type = Datagram_Connection_Option_MaxDataSize;
	tmp = (uint16_t)(0xFFFF & (BIG_TEST_BUFFER_SIZE >> 16));
	op->option_value[0] = htons(tmp);
	tmp = (uint16_t)(0xFFFF & BIG_TEST_BUFFER_SIZE);
	op->option_value[1] = htons(tmp);
	buffer += 6;

	op = (datagram_connect_option_t *)buffer;
	op->len = 2;
	op->option_type = Datagram_Connection_Option_WindowSize;
	rx_window_size = DatagramGetUnacknowledgedWindowSize(dgh->ConnectionDetails.net);
	tmp = (uint16_t)(0xFFFF & (rx_window_size >> 16));
	op->option_value[0] = htons(tmp);
	tmp = (uint16_t)(0xFFFF & rx_window_size);
	op->option_value[1] = htons(tmp);
	buffer += 6;

	len = (uint16_t)(buffer - (uint8_t *)(dh + 1));
	tmp = len + ntohs(dh->length);
	dh->length = htons(tmp);

	return len;
}

int SendConnectRequestDatagram(DatagramHandler_t *dgh, network_packet_info_t *details)
{
	int res;
	uint8_t *dg;
	buffer_header_t *mb;
	datagram_header_t *dh;
	uint32_t ts;

	OS_SYS_ASSERT(0 != dgh);
	OS_SYS_ASSERT(0 != details);

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return DATAGRAM_ERROR_RESOURCE_ALLOCATION;
	}

	dgh->ConnectionDetails = *details;

	dg = mb->buffer;
	dh = (datagram_header_t *)(dg + dgh->ConnectionDetails.payload_offset);

	dgh->TransmitterTransactionID++;
	ts = DatagramTimeStampTime();
	CreateDatagramHeaderBE(dh, Datagram_SystemRequest, htons(DataGram_System_Request_Tag_ConnectRequest), 0, htonl(dgh->TransmitterTransactionID), htonl(ts));

	mb->data = mb->buffer;
	mb->data_length = dgh->ConnectionDetails.payload_offset + sizeof(datagram_header_t);

	mb->data_length += datagram_AddConnectOptions(dgh, details, dh);

	AddLowerLevelHeadersToDatagram(dgh, mb->data, mb->data_length - dgh->ConnectionDetails.payload_offset);

	res = TransmitDatagramMB(dgh, mb);
	return res;
}

int SendDisconnectRequestDatagram(DatagramHandler_t *dgh)
{
	int res;
	buffer_header_t *mb;
	network_interface_t *net;
	datagram_header_t *dh;
	uint32_t ts;

	OS_SYS_ASSERT(0 != dgh);

	if (!dgh->Connected)
	{
		return -1;
	}

	net = dgh->ConnectionDetails.net;
	OS_SYS_ASSERT(0 != net);

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return DATAGRAM_ERROR_RESOURCE_ALLOCATION;
	}

	mb->data = mb->buffer;
	dh = (datagram_header_t *)(mb->data + dgh->ConnectionDetails.payload_offset);
	dgh->TransmitterTransactionID++;

	ts = DatagramTimeStampTime();
	CreateDatagramHeaderBE(dh, Datagram_SystemRequest, htons(DataGram_System_Request_Tag_DisconnectRequest), 0, htonl(dgh->TransmitterTransactionID++), htonl(ts));
	mb->data_length = dgh->ConnectionDetails.payload_offset + sizeof(datagram_header_t);
	res = TransmitDatagramMB(dgh, mb);
	return res;
}
// ---------------------------------------------------------------------------------------------------------------------------------
int DeliverDatagram(DatagramHandler_t *dgh, uint8_t *dg, uint16_t length, uint32_t transaction_id, uint32_t offset, int retries)
{
	int res = -1;
	int i;
	uint32_t time_stamp;
	uint32_t timeout_ms;
	datagram_header_t *dgHeader = (datagram_header_t *)(dg + dgh->ConnectionDetails.payload_offset);

	dgh->AckTransactionId = transaction_id;
	dgh->AckOffset = offset;

	timeout_ms = dgh->Rttm.rto;
	timeout_ms = (0 == timeout_ms) ? 1 : timeout_ms;

#if 0
	while(OS_SYS_RESULT_OK == OS_SYS_GETSEMAPHORE(dgh->AckHappened, OS_SYS_TIMEOUT_NO_WAIT));
#else
	OS_SYS_RESETSEMAPHORE(dgh->AckHappened);
#endif

	for (i = 0; i < retries; i++)
	{
		if (!dgh->Connected)
		{
			return -1;
		}

#if defined(DATAGRAM_TRACK_RETRANSMITS)
		dgHeader->retransmit_count = (255 >= i) ? ((uint8_t)i) : 255;
#endif
		time_stamp = DatagramTimeStampTime();
		dgHeader->time_stamp = htonl(time_stamp);
		AddLowerLevelHeadersToDatagram(dgh, dg, ntohs(dgHeader->length));

		if (0 == i)
		{
			dgh->segment_count++;
		}
		else
		{
			dgh->retry_count++;
		}

		res = TransmitDatagram(dgh, dg, length);

		if (0 <= res)
		{
			res = OS_SYS_GETSEMAPHORE(dgh->AckHappened, OS_SYS_MS_TO_TICKS(timeout_ms));
			if (OS_SYS_RESULT_OK == res)
			{
				res = dgh->LastAckIsNack ? DATAGRAM_ERROR_NACK_RECEIVED : 0;
				return res;
			}
			/*
			else
			{
				PRINTF("%s(): Wait for semaphore has returned: %d\r\n", __FUNCTION__, res);
			}
			*/
		}
	}

#if defined(NETWORK_VERBOSE_DATAGRAM)
	if (0 != (network_verbose & NETWORK_VERBOSE_DATAGRAM))
	{
		PRINTF("Timeout in %s()\r\n", __FUNCTION__);
		PrintRTTM(&(dgh->Rttm));
		PRINTF("Transaction ID = %08x Offset = %08x ACK TransactionID = %08x ACK Offset = %08x, isNACK = %d\r\n",
				transaction_id, offset, dgh->AckTransactionId, dgh->AckOffset, dgh->LastAckIsNack);
	}
#endif
	return DATAGRAM_ERROR_ACK_TIMEOUT;
}

//------------------------------------
int Datagram_Check_TX_Inactivity_Timeout(DatagramHandler_t *dgh)
{
	uint32_t now = DatagramTimeStampTime();
	return (now - dgh->tx_lastack_time) > dgh->tx_inactivity_timeout;
}
//------------------------------------
// Busy wait to produce a gap between sending out packets.
void DatagramMicrosecondDelay(uint32_t us_dly)
{
	uint64_t start;
	uint64_t now;
	uint64_t wait_time;
	uint32_t ms;

	if (0 == us_dly)
	{
		return;
	}

	ms = us_dly / 1000;

	if (0 < ms) // We are in millisecond territory.
	{
		us_dly -= (1000 * ms);

		if (0 != us_dly) // Just round up for now.
		{
			ms += 1;
			us_dly = 0;
		}

		OS_SYS_MS_SLEEP(ms);
		return;
	}

	// Approximation for times much smaller than 1ms.
	// 500us is 0x8000_0000 in the HireTimer fractional part so (us_dly * 0x8000_0000)/500us is the difference in the count.
	// To simplify the calculation we just multiply by 4294967.
	wait_time = (uint64_t)(4294967 * us_dly);
	start = HiresTime();

	do
	{
		now = HiresTime();
	} while ((now - start) < wait_time);
}
// -----------------------------------
void DatagramAdjustGap(DatagramHandler_t *dgh, uint32_t segment_count, uint32_t retry_count)
{
	OS_SYS_DECLARE_CRITICAL_STATE();

	if (0 < retry_count)
	{
	    if ((2 * retry_count) > segment_count)
	    {
	        dgh->usGap += 50;
	    }
	    else if ((4 * retry_count) > segment_count)
	    {
	    	dgh->usGap += 20;
	    }
	    else if ((8 * retry_count) > segment_count)
	    {
	    	dgh->usGap += 4;
	    }
	    else if (2 < retry_count)
	    {
	    	dgh->usGap += 2;
	    }
	}
	else
	{
	    if (0 < dgh->usGap)
	    {
	    	dgh->usGap -= 1;
	    }
	}

	if (dgh->usGapMax < dgh->usGap)
	{
		dgh->usGap = dgh->usGapMax;
	}

	OS_SYS_CRITICAL_ENTER();
		dgh->segment_count = segment_count;
		dgh->retry_count = retry_count;
	OS_SYS_CRITICAL_EXIT();
}

// ----------------------------------------------------------------------------------------------------------
int DatagramInit(void)
{
	DatagramHandler_t *dgh = &dgHandler;
	dgh->SegmentedMB = 0;
	ResetDatagramHandlerState(dgh);
	dgh->Connected = false;
	OS_SYS_CREATESEMAPHORE(dgh->AckHappened, 0);
	OS_SYS_CREATESEMAPHORE(dgh->SegmentAckEvent, 0);
	dgh->PhDev = 0;
	SetEchoReplyDelay(dgh, 0);
	dgh->usGapMax = 200;
	dgh->MaxRxPayload = DATAGRAM_PROTO_MAX_RX_PAYLOAD_SIZE;
	dgh->MaxRxPayload = DATAGRAM_PROTO_DEFAULT_DATAGRAM_PAYLOAD_SIZE; // Temporary.
	dgh->MaxTxPayload = dgh->MaxRxPayload;
	dgh->SegmentSize = DATAGRAM_PROTO_DEFAULT_DATAGRAM_PAYLOAD_SIZE;
	dgh->segment_acks_sent = 0;
	dgh->tx_inactivity_timeout = 30000; // Milliseconds for now.
	// network_verbose |= NETWORK_VERBOSE_DATAGRAM;
	return 0;
}
#endif // CONFIG_USE_DATAGRAM_BASED_TRANSPORT

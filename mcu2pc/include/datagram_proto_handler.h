/*
* datagram_proto_handler.h
*
*  Created on: Dec. 16, 2022
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*      Copyright (c) Andras Zsoter 2022-2025.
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

#ifndef DATAGRAM_PROTO_HANDLER_H_
#define DATAGRAM_PROTO_HANDLER_H_
#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include <datagram_proto.h>

#if defined(CONFIG_USE_DATAGRAM_BASED_TRANSPORT)

#include <os_sys.h>


//#define DATAGRAM_RECVMAP_UNIT 1024 /* 1K */
PACKED_STRUCTURE(struct datagram_recv_report_entry
{
	uint32_t offset;
	uint32_t length;
});
typedef struct datagram_recv_report_entry datagram_recv_report_entry_t;

#define DATAGRAM_RECVMAP_ENTRIES 128 /* For a 1K memory footprint 8 * 128 = 1024 */


struct DgRTTMState
{
	uint32_t srtt;
	uint32_t rtt_var;
	uint32_t rto;
};

struct DatagramHandler
{
	  bool TransmittingSegmented;			// True if we are in the middle of transmitting a multi-datagram (segmented) blob.
	  bool ReceivingSegmented;				// True if we are in the middle of receiving a multi-datagram (segmented) blob.
	  bool Connected;						// True if we are connected to a peer.
	  uint32_t TransmitterTransactionID;	// Transmitter transaction ID.
	  uint32_t ReceiverTransactionID;		// Receiver transaction ID.
	  int32_t FullPacketLength;				// The length of the last received full packet.
	  uint32_t FullPacketTransactionRecvID;	// Transaction ID of the last received full packet.
	  buffer_header_t *SegmentedMB;			// Buffer where the user data goes for segmented blobs.
	  int32_t SegmentedLength;				// The length of the segmented blob being received.
	  uint32_t SegmentedXmitID;				// Transaction ID for segmented blob being transmitted.
	  uint32_t SegmentedRecvID;				// Transaction ID for the segmented blob being received.
	  OS_SYS_Semaphore AckHappened;			// This semaphore is posted when an ACK/NACK packed corresponding to the current transaction is received.
	  OS_SYS_Semaphore SegmentAckEvent;		// A segment Ack has come in.
	  uint32_t AckTransactionId;			// The transaction ID we expect to see in an ACK/NACK packet.
	  uint32_t AckOffset;					// The offset we expect to see in an ACK/NACK packet.
	  bool     LastAckIsNack;				// True if the last acknowledgment was a NACK.
	  packetized_datagram_handler_dev_t *PhDev;	// The handler of the packetized communication protocol that is encapsulated in this protocol.
	  network_packet_info_t ConnectionDetails; // Connection details (peer address, port number, etc.).
	  uint64_t EchoReplyDelay;				// Echo reply delay in HiRes units (system dependent).
	  struct DgRTTMState Rttm;				// Data for round trip time calculations.
	  uint32_t rx_offset;
	  uint32_t rx_length;
	  // ---------------------------------------------------------------------------
	  uint16_t MaxTxPayload;				// Maximum payload the peer is capable of receiving.
	  uint16_t MaxRxPayload;				// Maximum incoming payload size we can handle.
	  uint16_t SegmentSize;					// The payload size of a data segment we send out.
	  // ------------------------ For observability ---------------------------------
	  uint32_t segment_count;				// Number of segments sent out during the last multi-segment transmission.
	  uint32_t retry_count;					// Number of retries for the last multi-segment transmission.
	  uint32_t segment_ack_count;			// Number of segment ACKs seen.
	  uint32_t segment_nak_count;			// Number of segment NAKs seen.
	  uint32_t segment_acks_sent;			// Number of segment ACKS sent.
	  uint32_t segment_acks_reported;		// Number of segment ACKs reported by the peer.
	  uint64_t rx_start_time;				// For timing receive operations.
	  uint64_t dt_rx;						// For timing receive operations.
	  uint64_t dt_tx;						// For timing transmit operations.
	  // ---------------------------------------------------------------------------
	  uint32_t tx_inactivity_timeout;		// Measured in the same units as the time stamps.
	  uint32_t tx_lastack_time;				// When was the last ack received during a multi-segment transfer.
	  // ---------------------------------------------------------------------------
	  uint32_t usGap;						// Gap between packet for transmitting multi-datagram (segmented) blob (in microseconds).
	  uint32_t usGapMax;					// The maximum value of usGap (microseconds).
	  // ---------------------------------------------------------------------------
	  // uint32_t rx_window;					// Receive (our) window size measured in datagram packets.
	  uint32_t tx_window;					// Transmit (the peer's) window size measured in datagram packets.
	  uint32_t tx_offset0;					// The offset of the first data segment in the AckMap.
	  uint8_t  recv_map_index;				// Index into the recv map;
	  int8_t AckedMap[(sizeof(big_test_buffer) / DATAGRAM_PROTO_MIN_TX_PAYLOAD_SIZE) + 1]; // Map of ACKs received during a segmented blob transmission.
	  datagram_recv_report_entry_t RecvMap[DATAGRAM_RECVMAP_ENTRIES];
};

extern int RegisterDataConsumer(DatagramHandler_t *dgh, packetized_datagram_handler_dev_t *dev);

#endif // CONFIG_USE_DATAGRAM_BASED_TRANSPORT

#ifdef __cplusplus
}
#endif
#endif /* DATAGRAM_PROTO_HANDLER_H_ */

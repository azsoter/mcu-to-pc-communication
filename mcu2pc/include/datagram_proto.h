/*
* datagram_proto.h
*
*  Created on: Oct 12, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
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

#ifndef DATAGRAM_PROTO_H_
#define DATAGRAM_PROTO_H_

#ifdef __cplusplus
extern "C" {
#endif

// A Simple Datagram-based Transport Protocol
// It uses datagrams to wrap and transport chunks of data from one system to another.
// Datagrams have their own header that and they could  in theory be transported
// over anything that can send not too small chunks of data.

#include <stdint.h>
#include <mcu2pc_config.h>

#if defined(CONFIG_USE_DATAGRAM_BASED_TRANSPORT)

#include <network.h>

#define DATAGRAM_TRACK_RETRANSMITS

enum datagram_type
{

        Datagram_Segment = 0x00,            // Data segment of a multi-datagram packet.
		Datagram_SegmentedStart = 0x01,     // Initialize the transmission of a multi-segment packet.
		Datagram_SegmentedEnd = 0x02,       // End of a multi-segment packet.
		Datagram_FullPacket = 0x03,         // Self contained data packet.
		Datagram_SegmentACK = 0x04,
		Datagram_SegmentNACK = 0x08,
		Datagram_SegmentedStartACK = 0x05,
		Datagram_SegmentedStartNACK = 0x09,
		Datagram_SegmentedEndACK = 0x06,
		Datagram_SegmentedEndNACK = 0x0A,
		Datagram_FullPacketACK = 0x07,
		Datagram_FullPacketNACK = 0x0B,
		Datagram_SystemRequest = 0x0C,       // Not user data, internal to this protocol.
		Datagram_Max = Datagram_SystemRequest,
		Datagram_Undefined = 0xFF
};
typedef enum datagram_type datagram_type_t;

#define DataGram_System_Request_Tag_EchoRequest			0x0000  // Echo Request
#define DataGram_System_Request_Tag_EchoReply    		0x8000  // Echo Reply
#define DataGram_System_Request_Tag_ResetRequest 		0x0001  // Reset request (you should reset yourself).
#define DataGram_System_Request_Tag_ResetNotification	0x0002  // Reset notification (I have been reset).
#define DataGram_System_Request_Tag_DisconnectRequest   0x0003  // Disconnect Request.
#define DataGram_System_Request_Tag_DisconnectAccept    0x8003  // Disconnect Accept.
#define DataGram_System_Request_Tag_DisconnectReject    0xC003  // Disconnect Reject.
#define DataGram_System_Request_Tag_ConnectRequest      0x0004  // Connect Request.
#define DataGram_System_Request_Tag_ConnectAccept       0x8004  // Connect Accept.
#define DataGram_System_Request_Tag_ConnectReject       0xC004  // Connect Reject.
#define DataGram_System_Request_Tag_DiscoveryRequest    0x0FFF  // Discovery Request (can be broadcast).
#define DataGram_System_Request_Tag_DiscoveryReply      0x8FFF  // Discovery Reply.

#define Datagram_Discovery_Role_Mask					0xFF000000
#define Datagram_Discovery_Role_Device					0x01000000
#define Datagram_Discovery_Role_Console					0x02000000

#define Datagram_Connection_Option_MinSegmentSize		0x01	// The smallest segment size the sender can use while transmitting segmented data.
#define Datagram_Connection_Option_MaxPayloadSize		0x02	// The maximum payload size the sender can receive.
#define Datagram_Connection_Option_MaxDataSize			0x03  	// The maximum packet size the sender can receive.
#define Datagram_Connection_Option_WindowSize			0x04	// The number of unacknowledged packets that may be buffered by the peer.

PACKED_STRUCTURE(struct datagram_header
{
	uint8_t type;
	uint8_t retransmit_count; // For debugging only.
	uint16_t tag;
	uint32_t offset;
	uint32_t transaction_id;
	uint16_t length; // The length of the datagram.
	uint8_t  reserved;
	uint8_t  header_size; // The size of the entire header (for forward compatibility in case it changes in future versions).
	uint32_t time_stamp;
});
typedef struct datagram_header datagram_header_t;

PACKED_STRUCTURE(struct datagram_connect_option
{
	uint8_t len; // 16-bit units.
	uint8_t	option_type;
	uint16_t option_value[];
});
typedef struct datagram_connect_option datagram_connect_option_t;

#define DATAGRAM_ERROR_TX_ERROR_NO_BUFFER -2
#define DATAGRAM_ERROR_TX_FAILED -3
#define DATAGRAM_ERROR_RESOURCE_ALLOCATION -4
#define DATAGRAM_ERROR_NACK_RECEIVED -8
#define DATAGRAM_ERROR_NO_ACK -9
#define DATAGRAM_ERROR_ACK_TIMEOUT -10

extern uint16_t datagram_handler_port;
typedef struct DatagramHandler DatagramHandler_t;
extern DatagramHandler_t dgHandler;

extern int SendEchoRequestDatagramWithTimeStamp(DatagramHandler_t *dgh);
extern uint64_t GetEchoRelyDatagramDelay(DatagramHandler_t *dgh);
extern int SendConnectRequestDatagram(DatagramHandler_t *dgh, network_packet_info_t *details);
extern int SendDisconnectRequestDatagram(DatagramHandler_t *dgh);

extern int ProcessDataGram(DatagramHandler_t *dgh, network_packet_info_t *np, datagram_header_t *dh, int length, uint8_t *output, int output_length);
extern void ResetDatagramHandlerState(DatagramHandler_t *dgh);
extern int Datagram_Check_TX_Inactivity_Timeout(DatagramHandler_t *dgh);
extern int DatagramInit(void);

#endif // CONFIG_USE_DATAGRAM_BASED_TRANSPORT

#ifdef __cplusplus
}
#endif
#endif /* DATAGRAM_PROTO_H_ */

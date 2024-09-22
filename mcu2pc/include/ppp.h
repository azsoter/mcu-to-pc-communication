/*
* ppp.h
*
*  Created on: Oct 14, 2023
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2023-2024.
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

#ifndef PPP_H_
#define PPP_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <network_config.h>

#if defined(NETWORK_PPP_SUPPORTED)
#include <stdint.h>
#include <os_sys.h>
#include <network.h>

#define PPP_MAX_MRU 1500

#define PPP_PROTOCOL_PADDING        0x0001
#define PPP_PROTOCOL_IP             0x0021
#define PPP_PROTOCOL_LCP            0xc021
#define PPP_PROTOCOL_IPCP           0x8021
#define PPP_PROTOCOL_IPV6CP         0x8057
#define PPP_PROTOCOL_IPV6         	0x0057
#define PPP_PROTOCOL_PAP            0xc023
#define PPP_PROTOCOL_LQR            0xc025
#define PPP_PROTOCOL_CHAP			0xc223


#define PPP_PHASE_LINK_DEAD		 0x00
#define PPP_PHASE_ESTABLISH		 0x01
#define PPP_PHASE_AUTHENTICATE	 0x02
#define PPP_PHASE_TERMINATE		 0x03
#define PPP_PHASE_NETWORK		 0x04

#define PPP_TRANSITION_DOWN      	0x01
#define PPP_TRANSITION_UP        	0x02
#define PPP_TRANSITION_OPENED		0x03
#define PPP_TRANSITION_AUTH		 	0x04 //????
#define PPP_TRANSITION_CLOSING      0x05
#define PPP_TRANSITION_FAIL      	0x06


#define PPP_EVENT_IPCP_UP			0x21
#define PPP_EVENT_IPCP_DOWN			0x22
#define PPP_EVENT_IPV6CP_UP			0x24
#define PPP_EVENT_IPV6CP_DOWN		0x25

#define PPP_FLAG_BYTE 				0x7E
#define PPP_ADDRESS_BYTE			0xFF
#define PPP_CONTROL_UI				0x03 // Unnumbered information.

#define PPP_CONTROL_ESCAPE_BYTE		0x7D
#define PPP_ESCAPE_MASK				0x20

#define PPP_RX_PACKET_BUFFER_SIZE 1520
#define PPP_TX_BUFFER_SIZE PPP_MAX_MRU

#define PPPINITFCS16    0xffff  /* Initial FCS value */
#define PPPGOODFCS16    0xf0b8  /* Good final FCS value */

// ------------------------- LCP ----------------------------------------------
#define PPP_LCP_EVENT_UP			0
#define PPP_LCP_EVENT_DOWN			1
#define PPP_LCP_EVENT_OPEN			2
#define PPP_LCP_EVENT_CLOSE			3
#define PPP_LCP_EVENT_AUTH_FAIL		4

// From RFC 1548 Section 4.2
#define PPP_LCP_STATE_INITIAL		0
#define PPP_LCP_STATE_STARTING		1
#define PPP_LCP_STATE_CLOSED		2
#define PPP_LCP_STATE_STOPPED		3
#define PPP_LCP_STATE_CLOSING		4
#define PPP_LCP_STATE_STOPPING		5
#define PPP_LCP_STATE_REQ_SENT		6
#define PPP_LCP_STATE_ACK_RCVD		7
#define PPP_LCP_STATE_ACK_SENT		8
#define PPP_LCP_STATE_OPENED		9
#define PPP_LCP_STATE_Count			(PPP_LCP_STATE_OPENED + 1)

#define PPP_CODE_CONFIG_REQ		1       // Configure-Request
#define PPP_CODE_CONFIG_ACK		2       // Configure-Ack
#define PPP_CODE_CONFIG_NAK		3       // Configure-Nak
#define PPP_CODE_CONFIG_REJ		4       // Configure-Reject
#define PPP_CODE_TERMINATE_REQ	5       // Terminate-Request
#define PPP_CODE_TERMINATE_ACK	6       // Terminate-Ack
#define PPP_CODE_CODE_REJ		7       // Code-Reject
#define PPP_CODE_PROTO_REJ		8       // Protocol-Reject
#define PPP_CODE_ECHO_REQ		9       // Echo-Request
#define PPP_CODE_ECHO_REPLY		10      // Echo-Reply
#define PPP_CODE_DISCARD		11      // Discard-Request


#define PPP_LCP_CONFIG_OPTION_MRU	1       // Maximum-Receive-Unit
#define PPP_LCP_CONFIG_OPTION_ACCM	2       // Async-Control-Character-Map
#define PPP_LCP_CONFIG_OPTION_AUTH	3       // Authentication-Protocol
#define PPP_LCP_CONFIG_OPTION_QUAL	4       // Quality-Protocol
#define PPP_LCP_CONFIG_OPTION_MAGIC	5       // Magic-Number
//#define PPP_LCP_CONFIG_OPTION_RESERVED 6    // RESERVED
#define PPP_LCP_CONFIG_OPTION_PCOMP 7       // Protocol-Field-Compression
#define PPP_LCP_CONFIG_OPTION_ACCOMP 8      // Address-and-Control-Field-Compression

#define PPP_LCP_DEFAULT_ASYNC_MAP	0xFFFFFFFF
// ----------------------------- IPCP ------------------------------------------
#define PPP_IPCP_OPTION_IP_ADDRESSES	1
#define PPP_IPCP_OPTION_COMPRESSION		2
#define PPP_IPCP_OPTION_IP_ADDRESS		3

#define PPP_IPCP_OPTION_PRIMARY_DNS	   129	// RFC 1877
#define PPP_IPCP_OPTION_SECONDARY_DNS  131	// RFC 1877
// ----------------------------------------
#define PPP_IPV6CP_OPTION_INTERFACE_ID	1
// -----------------------------------------------------------------------------
#define PPP_PAP_AUTHENTICATE_REQUEST	1
#define PPP_PAP_AUTHENTICATE_ACK		2
#define PPP_PAP_AUTHENTICATE_NAK		3
// -----------------------------------------------------------------------------
#define PPP_LCP_CHAP_ALGORITHM_MD5		5

#define PPP_CHAP_CHALLENGE				1
#define PPP_CHAP_RESPONSE				2
#define PPP_CHAP_SUCCESS				3
#define PPP_CHAP_FAILURE				4
// -----------------------------------------------------------------------------
#define PPP_CHAP_CHALLENGE_DWORDS 8

struct ppp_state
{
	void *dev;				// Lover level device (e.g. serial port) used for communication.
	network_interface_t *net;	// Higher level interface to handle Internet traffic.
	OS_SYS_Semaphore TransmitterLock;
	uint8_t  phase;
	uint32_t our_accm;	// Map of characters the we want encoded.
	uint32_t peer_accm;	// Map of characters the peer wants encoded.

	uint32_t our_magic;
	uint32_t peer_magic;

	// -------- RFC 1548 ----------------
	uint8_t  lcp_state;
	uint8_t  lcp_id;	// LCP packet 'identifier' field.
	uint16_t peer_mru;
	uint32_t restart_timer_timeout_ms; 	// Time between resending requests.
	uint32_t idle_timeout_ms; 			// Idle timeout in milliseconds, after which we send an echo request.
	OS_SYS_Time timeout_start;			// The actual start of a timeout period, in OS timer ticks.
	OS_SYS_Time receiver_idle_timeout_start;
	uint16_t max_terminate;
	uint16_t max_configure;
	uint16_t max_failure;
	uint16_t retry_count;		// Counts retries (for configure, terminate, etc.)
	uint16_t echo_requests_sent; // How many echo requests have been sent without seeing an echo reply.
	// ---------------------------------
#if defined(NETWORK_IPV4_SUPPORTED)
	uint32_t our_ipv4;
	uint32_t peer_ipv4;
#if defined(NETWORK_DNS_SUPPORT)
	uint32_t primary_dns;
	uint32_t secondary_dns;
#endif
	OS_SYS_Time ipcp_timeout_start;
	uint16_t ipcp_retry_count;		// Counts retries (for configure, terminate, etc.)
	uint8_t  ipcp_state;
	uint8_t	 ipcp_id;				// Identifier for IPCP
#endif
	// ---------------------------------
#if defined(NETWORK_IPV6_SUPPORTED)
	uint8_t our_interface_id[8];
	uint8_t peer_interface_id[8];
	OS_SYS_Time ipv6cp_timeout_start;
	uint16_t ipv6cp_retry_count;		// Counts retries (for configure, terminate, etc.)
	uint8_t  ipv6cp_state;
	uint8_t	ipv6cp_id;					// Identifier for IPV6CP
#endif
	// ---------------------------------
	OS_SYS_Time authentication_timeout_start; // Timeout timer for authentication.
	OS_SYS_Time last_authentication_time;
	uint16_t authentication_protocol;
	uint16_t we_require_authentication;		// Zero if we don't want to authenticate the peer, or the protocol number.
	uint16_t auth_retry_count;
	uint32_t chap_reauthentication_period_ms;
	uint32_t chap_challenge[PPP_CHAP_CHALLENGE_DWORDS];
	uint8_t	 auth_id;
	int8_t peer_wants_authentication;
	int8_t we_are_authenticated;	// True if the peer has ack-ed our authentication.
	int8_t peer_is_authenticated;	// True if we have aceted (ACK-ed) the peer's authentication.
	// ---------------------------------
#if defined(PPP_ALLOW_SERIAL_TIMEOUT)
	int8_t	serial_tx_timed_out;
#endif
	uint16_t out_byte_cnt;			// Per packet byte output for observability.
	uint16_t rx_fcs;
	uint16_t tx_fcs;
	uint16_t rx_packet_length;
//	uint16_t tx_packet_length;
	uint8_t  rx_packet_buffer[PPP_RX_PACKET_BUFFER_SIZE];
	uint8_t  tx_buffer[PPP_TX_BUFFER_SIZE];
};
typedef struct ppp_state ppp_state_t;

extern void ppp_lock_transmitter(ppp_state_t *ppp);
extern void ppp_unlock_transmitter(ppp_state_t *ppp);

extern void ppp_output_frame_start(ppp_state_t *ppp, uint16_t protocol);
extern void ppp_output_ncp_packet_header(ppp_state_t *ppp, uint8_t code, uint8_t identifier, uint16_t length);
extern void ppp_output_bytes(ppp_state_t *ppp, const uint8_t *buffer, unsigned int length);
extern void ppp_output_byte(ppp_state_t *ppp, uint8_t b);
extern void ppp_output_word(ppp_state_t *ppp, uint16_t w);
extern void ppp_output_dword(ppp_state_t *ppp, uint32_t dw);
extern void ppp_output_frame_end(ppp_state_t *ppp);

extern void ncp_send_config_response(ppp_state_t *ppp, uint16_t protocol, uint8_t *options, uint16_t options_length, uint8_t identifier, uint8_t response, uint8_t *rec);
extern void ppp_ncp_send_terminate_ack(ppp_state_t *ppp, uint16_t protocol, uint8_t identifier);

extern void ppp_process_lcp_packet(ppp_state_t *ppp, uint8_t *packet);
extern void ppp_lcp_process_event(ppp_state_t *ppp, uint8_t event);
extern void ppp_lcp_periodic(ppp_state_t *ppp);
extern void ppp_lcp_send_protocol_reject(ppp_state_t *ppp, uint16_t protocol, uint8_t *packet, unsigned int packet_len);

extern void ppp_process_pap_packet(ppp_state_t *ppp, uint8_t *packet);
extern void ppp_pap_periodic(ppp_state_t *ppp);
extern int ppp_check_if_pap_is_possible(ppp_state_t *ppp);

extern void ppp_process_chap_packet(ppp_state_t *ppp, uint8_t *packet);
extern void ppp_chap_periodic(ppp_state_t *ppp);
extern int ppp_check_if_chap_is_possible(ppp_state_t *ppp, uint8_t algorithm);

#if defined(NETWORK_IPV6_SUPPORTED)
extern void ppp_process_ipv6cp_packet(ppp_state_t *ppp, uint8_t *packet);
extern void ppp_ipv6cp_periodic(ppp_state_t *ppp);
extern void ppp_process_incoming_ipv6(ppp_state_t *ppp, uint8_t *packet, uint16_t packet_length, uint8_t *output_buffer, int output_buffer_length);
extern void ppp_ipv6_periodic(ppp_state_t *ppp);
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
extern void ppp_process_ipcp_packet(ppp_state_t *ppp, uint8_t *packet);
extern void ppp_ipcp_periodic(ppp_state_t *ppp);
extern void ppp_process_incoming_ipv4(ppp_state_t *ppp, uint8_t *packet, uint16_t packet_length, uint8_t *output_buffer, int output_buffer_length);
#endif

extern void ppp_handle_transition_event(ppp_state_t *ppp, uint8_t transition);

//---------------------------------------------------------------------------
// These functions need to be supplied by the application:
extern const char *ppp_auth_my_name(uint16_t protocol, void *peer);
extern const char *ppp_auth_secret(uint16_t protocol, void *peer, const char *name);
//---------------------------------------------------------------------------

// Only these should be called from outside PPP.
extern void ppp_loop(void *p);
extern void ppp_periodic(ppp_state_t *ppp);
extern int  ppp_output_internet_packet(ppp_state_t *ppp, uint16_t protocol, uint8_t *buffer, unsigned int length);
extern int ppp_init(ppp_state_t *ppp, void *dev, network_interface_t *net);

#endif /* NETWORK_PPP_SUPPORTED */

#ifdef __cplusplus
}
#endif

#endif /* PPP_H_ */

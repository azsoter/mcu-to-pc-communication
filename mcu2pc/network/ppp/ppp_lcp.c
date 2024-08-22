/*
* ppp_lcp.c
*
*  Created on: Oct 15, 2023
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

#include <ppp.h>

#if defined(NETWORK_PPP_SUPPORTED)

#include <printing.h>
#include <string.h>
#include <os_sys.h>
#include <alloca.h>

// From RFC 1548
// https://www.rfc-editor.org/rfc/rfc1548
//
// A summary of the Link Control Protocol packet format is shown below.
// The fields are transmitted from left to right.
//
//   0                   1                   2                   3
//   0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
//  +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
//  |     Code      |  Identifier   |            Length             |
//  +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
//  |    Data ...
//  +-+-+-+-+
//
static void ppp_output_lcp_packet_header(ppp_state_t *ppp, uint8_t code, uint8_t identifier, uint16_t length)
{
	ppp_output_ncp_packet_header(ppp, code, identifier, length);
}

// -------------------- Operations related to LCP state transitions -------------------------
static void lcp_goto_state(ppp_state_t *ppp, uint8_t state)
{
#if defined(NETWORK_VERBOSE_PPP_LCP)
	static const char *state_names[] = {
			"INITIAL", "STARTING", "CLOSED", "STOPPED",
			"CLOSING", "STOPPING", "REQUEST_SENT", "ACK_RECEIVED",
			"ACK_SENT", "OPENED"
	};
	const char *current_state;
	const char *target_state;
#endif

	if (state != ppp->lcp_state)
	{
#if defined(NETWORK_VERBOSE_PPP_LCP)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
		{
			current_state = (ppp->lcp_state < PPP_LCP_STATE_Count) ? state_names[ppp->lcp_state] : "???";
			target_state  = (state < PPP_LCP_STATE_Count) ? state_names[state] : "???";
			PRINTF("LCP State Transition from %s (%u) to %s (%u)\r\n", current_state, ppp->lcp_state, target_state, state);
		}
#endif
		ppp->lcp_state = state;
		switch(state)
		{
			case PPP_LCP_STATE_OPENED:
				if (0 == ppp->authentication_protocol)
				{
					ppp_handle_transition_event(ppp, PPP_TRANSITION_OPENED);
#if defined(NETWORK_VERBOSE_PPP_LCP)
					if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
					{
						PRINTF("LCP Connection has been established, ACCM ours = %08x peer's = %08x\r\n", ppp->our_accm, ppp->peer_accm);
					}
#endif
				}
				else
				{
					ppp_handle_transition_event(ppp, PPP_TRANSITION_AUTH);
				}
				break;

			case PPP_LCP_STATE_CLOSING:
				ppp_handle_transition_event(ppp, PPP_TRANSITION_CLOSING);
				break;

			case PPP_LCP_STATE_CLOSED:
				ppp_handle_transition_event(ppp, PPP_TRANSITION_DOWN);
				break;

			default:
				break;
		}

	}
}

static void lcp_send_configure_request(ppp_state_t *ppp, int restart_retries)
{
	uint16_t length;
#if defined(NETWORK_VERBOSE_PPP_LCP)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
	{
		PRINTF("%s(ppp)\r\n", __FUNCTION__);
	}
#endif

	if ((PPP_LCP_STATE_REQ_SENT == ppp->lcp_state) && !restart_retries)
	{
		if (0 == ppp->retry_count)
		{
			lcp_goto_state(ppp, PPP_LCP_STATE_STOPPED);
			return;
		}
		else
		{
			ppp->retry_count--;
		}
	}
	else
	{
		lcp_goto_state(ppp, PPP_LCP_STATE_REQ_SENT);
		ppp->retry_count = ppp->max_configure;
		ppp->lcp_id++;
	}

	length = 6 + 4;
	if (PPP_LCP_DEFAULT_ASYNC_MAP != ppp->our_accm)
	{
		length += 6;
	}

	if (PPP_PROTOCOL_PAP == ppp->we_require_authentication)
	{
		length += 4;
	}
	else if (PPP_PROTOCOL_CHAP == ppp->we_require_authentication)
	{
		length += 5;
	}

	ppp_output_frame_start(ppp, PPP_PROTOCOL_LCP);

	ppp_output_lcp_packet_header(ppp, PPP_CODE_CONFIG_REQ, ppp->lcp_id, length);

	ppp_output_byte(ppp, PPP_LCP_CONFIG_OPTION_MAGIC);
	ppp_output_byte(ppp, 6);
	ppp_output_dword(ppp, ppp->our_magic);

	if (PPP_LCP_DEFAULT_ASYNC_MAP != ppp->our_accm)
	{
		ppp_output_byte(ppp, PPP_LCP_CONFIG_OPTION_ACCM);
		ppp_output_byte(ppp, 6);
		ppp_output_dword(ppp, ppp->our_accm);
	}

	if (PPP_PROTOCOL_PAP == ppp->we_require_authentication)
	{
		ppp_output_byte(ppp, PPP_LCP_CONFIG_OPTION_AUTH);
		ppp_output_byte(ppp, 4);
		ppp_output_word(ppp, PPP_PROTOCOL_PAP);
	}
	else if (PPP_PROTOCOL_CHAP == ppp->we_require_authentication)
	{
		ppp_output_byte(ppp, PPP_LCP_CONFIG_OPTION_AUTH);
		ppp_output_byte(ppp, 5);
		ppp_output_word(ppp, PPP_PROTOCOL_CHAP);
		ppp_output_byte(ppp, PPP_LCP_CHAP_ALGORITHM_MD5);
	}
	ppp_output_frame_end(ppp);

	ppp->timeout_start = OS_SYS_GET_TIME_TICKS();
}

static void lcp_send_terminate_request(ppp_state_t *ppp)
{
#if defined(NETWORK_VERBOSE_PPP_LCP)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
	{
		PRINTF("%s(ppp)\r\n", __FUNCTION__);
	}
#endif

	if (PPP_LCP_STATE_CLOSING == ppp->lcp_state)
	{
		if (0 == ppp->retry_count)
		{
			lcp_goto_state(ppp, PPP_LCP_STATE_CLOSED);
			return;
		}
		else
		{
			ppp->retry_count--;
		}
	}
	else
	{
		lcp_goto_state(ppp, PPP_LCP_STATE_CLOSING);
		ppp->retry_count = ppp->max_terminate;
		ppp->lcp_id++;
	}

	ppp_output_frame_start(ppp, PPP_PROTOCOL_LCP);
	ppp_output_lcp_packet_header(ppp, PPP_CODE_TERMINATE_REQ, ppp->lcp_id, 4);
	ppp_output_frame_end(ppp);

	ppp->timeout_start = OS_SYS_GET_TIME_TICKS();
}

static void lcp_send_terminate_ack(ppp_state_t *ppp, uint8_t identifier)
{
	ppp_ncp_send_terminate_ack(ppp, PPP_PROTOCOL_LCP, identifier);
}

static void lcp_send_echo_request(ppp_state_t *ppp, uint8_t identifier, uint8_t *data, unsigned int data_len)
{
	PUTS("LCP Sending echo request.\r\n");
	ppp_output_frame_start(ppp, PPP_PROTOCOL_LCP);
	ppp_output_lcp_packet_header(ppp, PPP_CODE_ECHO_REQ, identifier, 8 + data_len);
	ppp_output_dword(ppp, ppp->our_magic);
	ppp_output_bytes(ppp, data, data_len);
	ppp_output_frame_end(ppp);
	ppp->echo_requests_sent++;
}

static void lcp_send_echo_reply(ppp_state_t *ppp, uint8_t identifier, uint8_t *data, unsigned int data_len)
{
	ppp_output_frame_start(ppp, PPP_PROTOCOL_LCP);
	ppp_output_lcp_packet_header(ppp, PPP_CODE_ECHO_REPLY, identifier, 8 + data_len);
	ppp_output_dword(ppp, ppp->our_magic);
	ppp_output_bytes(ppp, data, data_len);
	ppp_output_frame_end(ppp);
}
// ------------------------------------------------------------------------------------------
void ppp_lcp_send_protocol_reject(ppp_state_t *ppp, uint16_t protocol, uint8_t *packet, unsigned int packet_len)
{
	packet_len = (packet_len <= (ppp->peer_mru - 6)) ? packet_len : (ppp->peer_mru - 6);
	ppp_output_frame_start(ppp, PPP_PROTOCOL_LCP);
	ppp_output_lcp_packet_header(ppp, PPP_CODE_PROTO_REJ, ++(ppp->lcp_id), 6 + packet_len);
	ppp_output_word(ppp, protocol);
	ppp_output_bytes(ppp, packet, packet_len);
	ppp_output_frame_end(ppp);
}
// ------------------------------------------------------------------------------------------
// From RFC 1548
// https://www.rfc-editor.org/rfc/rfc1548
//
//   A summary of the Configuration Option format is shown below.  The
//   fields are transmitted from left to right.
//
//           0                   1
//           0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9
//          +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
//          |     Type      |    Length     |    Data ...
//          +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+

static void lcp_process_config_options(ppp_state_t *ppp, uint8_t *options, uint16_t options_length, uint8_t identifier)
{
	uint8_t *p = options;
	uint8_t option_type;
	uint8_t option_length;
	uint16_t mru;
	uint16_t auth_proto;
	uint32_t accm = PPP_LCP_DEFAULT_ASYNC_MAP;
	uint32_t magic;
	uint16_t option_count = 0;
	uint16_t cnt = 0;
	uint16_t acks =0;
	uint16_t nacks =0;
	uint8_t *rec;	// Record of ACK/NAK/Reject.

	ppp->peer_accm = PPP_LCP_DEFAULT_ASYNC_MAP;

	while(p < (options + options_length))
	{
		p += p[1];
		option_count++;
	}

	rec = alloca(option_count);
	memset(rec, PPP_CODE_CONFIG_REJ, option_count);

	p = options;

#if defined(NETWORK_VERBOSE_PPP_LCP)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
	{
		PRINTF("option count = %d\r\n", option_count);
	}
#endif

	while(p < (options + options_length))
	{
		option_type = p[0];
		option_length = p[1];
#if defined(NETWORK_VERBOSE_PPP_LCP)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
		{
			PRINTF("LCP CONFIG OPTION type=%d length = %d : ", option_type, option_length);
		}
#endif
		switch(option_type)
		{
			case PPP_LCP_CONFIG_OPTION_MRU:
				mru = 0x100 * p[2] + p[3];
#if defined(NETWORK_VERBOSE_PPP_LCP)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
				{
					PRINTF("MRU = %d\r\n", mru);
				}
#endif
				if (mru >= NETWORK_MIN_MTU)
				{
					ppp->peer_mru = mru;
					rec[cnt] = PPP_CODE_CONFIG_ACK;
					acks++;
				}
				break;

			case PPP_LCP_CONFIG_OPTION_ACCM:
				accm = 0x1000000 * p[2] + 0x10000 * p[3] + 0x100 * p[4] + p[5];
#if defined(NETWORK_VERBOSE_PPP_LCP)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
				{
					PRINTF("ASYNC MAP %08x\r\n", accm);
				}
#endif
				// Apparently the ACK needs to be sent before the negotiated ACCM becomes valid on the peer's end.
				// So don't do it here, ppp->peer_accm will be updated once we have sent the ack.
				rec[cnt] = PPP_CODE_CONFIG_ACK;
				acks++;
				break;

			case PPP_LCP_CONFIG_OPTION_AUTH:
				auth_proto = 0x100 * p[2] + p[3];

#if defined(NETWORK_VERBOSE_PPP_LCP)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
				{
					PRINTF("AUTHENTICATION PROTOCOL, protocol requested: 0x%04x\r\n", auth_proto);
				}
#endif

				if ((PPP_PROTOCOL_PAP == auth_proto) && ppp_check_if_pap_is_possible(ppp))
				{
					PUTS("Request for PAP\r\n");
					ppp->authentication_protocol = PPP_PROTOCOL_PAP;
					ppp->peer_wants_authentication = 1;
					rec[cnt] = PPP_CODE_CONFIG_ACK;
					acks++;
				}
				else if ((PPP_PROTOCOL_CHAP == auth_proto) && ppp_check_if_chap_is_possible(ppp, p[4]))
				{
					PUTS("Request for CHAP\r\n");
					ppp->authentication_protocol = PPP_PROTOCOL_CHAP;
					ppp->peer_wants_authentication = 1;
					rec[cnt] = PPP_CODE_CONFIG_ACK;
					acks++;
				}
				else
				{
					ppp->peer_wants_authentication = 0;
					ppp->authentication_protocol = 0;
					rec[cnt] = PPP_CODE_CONFIG_NAK;
					nacks++;
				}
				break;

			case PPP_LCP_CONFIG_OPTION_QUAL:
#if defined(NETWORK_VERBOSE_PPP_LCP)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
				{
					PUTS("QUALITY PROTOCOL\r\n");
				}
#endif
				break;

			case PPP_LCP_CONFIG_OPTION_MAGIC:
				magic = 0x1000000 * p[2] + 0x10000 * p[3] + 0x100 * p[4] + p[5];
#if defined(NETWORK_VERBOSE_PPP_LCP)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
				{
					PRINTF("MAGIC = %08x\r\n", magic);
				}
#endif
				if (magic == ppp->our_magic)
				{
					// Underlying interface (e.g. serial) may possibly be looped back.
					// Send a NAK with a different magic number.
					magic = NETWORK_RANDOM();
					p[2] = (uint8_t)((magic >> 24) & 0xFF);
					p[3] = (uint8_t)((magic >> 16) & 0xFF);
					p[4] = (uint8_t)((magic >> 8) & 0xFF);
					p[5] = (uint8_t)(magic & 0xFF);
					rec[cnt] = PPP_CODE_CONFIG_NAK;
					nacks++;
				}
				else
				{
					ppp->peer_magic = magic;
					rec[cnt] = PPP_CODE_CONFIG_ACK;
					acks++;
				}
				break;

			case PPP_LCP_CONFIG_OPTION_PCOMP:
#if defined(NETWORK_VERBOSE_PPP_LCP)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
				{
					PUTS("PROTOCOL FIELD COMPRESSION\r\n");
				}
#endif
				break;

			case PPP_LCP_CONFIG_OPTION_ACCOMP:
#if defined(NETWORK_VERBOSE_PPP_LCP)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
				{
					PUTS("ADDRESS AND CONTROL FIELD COMPRESSION\r\n");
				}
#endif
				break;

			default:
#if defined(NETWORK_VERBOSE_PPP_LCP)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
				{
					PUTS("???\r\n");
				}
#endif
				break;
		}
		p += option_length;
		cnt++;
	}

	if ((PPP_LCP_STATE_STOPPED == ppp->lcp_state) || (PPP_LCP_STATE_OPENED == ppp->lcp_state))
	{
		lcp_send_configure_request(ppp, 1);
	}

	if (option_count == acks)
	{
		ncp_send_config_response(ppp, PPP_PROTOCOL_LCP, options, options_length, identifier, PPP_CODE_CONFIG_ACK, rec);
		ppp->peer_accm = accm;
		if ((PPP_LCP_STATE_STOPPED == ppp->lcp_state) || (PPP_LCP_STATE_OPENED == ppp->lcp_state))
		{
			lcp_goto_state(ppp, PPP_LCP_STATE_ACK_SENT);
		} else if (PPP_LCP_STATE_ACK_RCVD == ppp->lcp_state)
		{
			lcp_goto_state(ppp, PPP_LCP_STATE_OPENED);
		}
	}
	else
	{
		if (0 != nacks)
		{
			ncp_send_config_response(ppp, PPP_PROTOCOL_LCP, options, options_length, identifier, PPP_CODE_CONFIG_NAK, rec);
		}

		if (option_count > (acks + nacks))
		{
			ncp_send_config_response(ppp, PPP_PROTOCOL_LCP, options, options_length, identifier, PPP_CODE_CONFIG_REJ, rec);
		}

		 if (PPP_LCP_STATE_ACK_SENT == ppp->lcp_state)
		 {
			 lcp_goto_state(ppp, PPP_LCP_STATE_REQ_SENT);
		 }
	}
}

static void lcp_process_config_ACK_NAK_options(ppp_state_t *ppp, uint8_t code, uint8_t *options, uint16_t options_length, uint8_t identifier)
{
	uint8_t *p = options;
	uint8_t option_type;
	uint8_t option_length;
	uint16_t auth_proto;
	uint32_t accm;
	uint32_t magic;

	while(p < (options + options_length))
	{
		option_type = p[0];
		option_length = p[1];
		PRINTF("LCP CONFIG ACK/NAK OPTION type=%d length = %d : ", option_type, option_length);
		switch(option_type)
		{
			case PPP_LCP_CONFIG_OPTION_MAGIC:
				magic = 0x1000000 * p[2] + 0x10000 * p[3] + 0x100 * p[4] + p[5];
				if (PPP_CODE_CONFIG_NAK == code)
				{
#if defined(NETWORK_VERBOSE_PPP_LCP)
					if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
					{
						PRINTF("Other side NAK-ed our magic. MAGIC = %08x\r\n", magic);
					}
#endif
					ppp->our_magic = NETWORK_RANDOM(); // Just pick a new MAGIC number.
				}
				break;

			case PPP_LCP_CONFIG_OPTION_ACCM:
				accm = 0x1000000 * p[2] + 0x10000 * p[3] + 0x100 * p[4] + p[5];
#if defined(NETWORK_VERBOSE_PPP_LCP)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
				{
					PRINTF("ASYNC MAP %08x\r\n", accm);
				}
#endif

				if (PPP_CODE_CONFIG_NAK == code)
				{
					// ppp->our_accm = accm;
					ppp->our_accm |= accm;	// Not sure what the proper action is, this seems reasonable.
				} else if (PPP_CODE_CONFIG_REJ == code)
				{
					ppp->our_accm = PPP_LCP_DEFAULT_ASYNC_MAP;  // Peer does not want to negotiate at all, just use the default map.
				}
				break;

			case PPP_LCP_CONFIG_OPTION_AUTH:
				if (PPP_CODE_CONFIG_NAK == code)
				{
					ppp->authentication_protocol = 0;
				} if (PPP_CODE_CONFIG_ACK == code)
				{
					auth_proto = 0x100 * p[2] + p[3];
					if (PPP_PROTOCOL_PAP == auth_proto)
					{
						PUTS("Peer Accepted PAP\r\n");
						ppp->authentication_protocol = PPP_PROTOCOL_PAP;
					}
					else if ((PPP_PROTOCOL_CHAP == auth_proto) && (PPP_LCP_CHAP_ALGORITHM_MD5 == p[4]))
					{
						PUTS("Peer Accepted CHAP\r\n");
						ppp->authentication_protocol = PPP_PROTOCOL_CHAP;
					}
				}
				break;

			default:
				break;
		}
		p += option_length;
	}
}

void ppp_process_lcp_packet(ppp_state_t *ppp, uint8_t *packet)
{
	uint8_t code = packet[0];
	uint8_t identifier = packet[1];
	uint16_t length = (256 * packet[2]) + packet[3];

#if defined(NETWORK_VERBOSE_PPP_LCP)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
	{
		PRINTF("%s code = %d state=%u\r\n", __FUNCTION__, code, ppp->lcp_state);
	}
#endif

	switch(code)
	{
		case PPP_CODE_CONFIG_REQ:
#if defined(NETWORK_VERBOSE_PPP_LCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
			{
				PRINTF("LCP CONFIG REQUEST identifier = 0x%04x, length=%d\r\n", identifier, length);
			}
#endif
			if (PPP_LCP_STATE_CLOSED == ppp->lcp_state)
			{
				lcp_send_terminate_ack(ppp, 0); // Unsolicited Terminate ACK.
				break;
			}
			lcp_process_config_options(ppp, packet + 4, length - 4, identifier);
			break;

		case PPP_CODE_CONFIG_ACK:
#if defined(NETWORK_VERBOSE_PPP_LCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
			{
				PRINTF("LCP CONFIG ACK identifier = 0x%04x, length=%d\r\n", identifier, length);
			}
#endif
			if (identifier == ppp->lcp_id)
			{
				ppp->retry_count = 0;

				if ((PPP_LCP_STATE_CLOSED == ppp->lcp_state) || (PPP_LCP_STATE_STOPPED == ppp->lcp_state))
				{
					lcp_send_terminate_ack(ppp, 0); // Unsolicited Terminate ACK.
				}  else if (PPP_LCP_STATE_ACK_SENT == ppp->lcp_state)
				{
					lcp_goto_state(ppp, PPP_LCP_STATE_OPENED);
				} else if (PPP_LCP_STATE_REQ_SENT == ppp->lcp_state)
				{
					lcp_goto_state(ppp, PPP_LCP_STATE_ACK_RCVD);
				}  else if (PPP_LCP_STATE_ACK_RCVD == ppp->lcp_state)
				{
					lcp_send_configure_request(ppp, 1);
				}
			}
			else
			{
#if defined(NETWORK_VERBOSE_PPP_LCP)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
				{
					PUTS("LCP: Stale or unsolicited CONFIG ACK\r\n");
				}
#endif
			}
			break;

		case PPP_CODE_CONFIG_NAK:
#if defined(NETWORK_VERBOSE_PPP_LCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
			{
				PRINTF("LCP CONFIG NAK identifier = 0x%04x, length=%d\r\n", identifier, length);
			}
#endif
			if ((PPP_LCP_STATE_CLOSED == ppp->lcp_state) || (PPP_LCP_STATE_STOPPED == ppp->lcp_state))
			{
				lcp_send_terminate_ack(ppp, 0); // Unsolicited Terminate ACK.
			}
			else if (identifier == ppp->lcp_id)
			{
				ppp->retry_count = 0;

				lcp_process_config_ACK_NAK_options(ppp, code, packet + 4, length - 4, identifier);

				if (PPP_LCP_STATE_ACK_SENT == ppp->lcp_state)
				{
					lcp_send_configure_request(ppp, 1);
					lcp_goto_state(ppp, PPP_LCP_STATE_ACK_SENT);
				} else if (PPP_LCP_STATE_REQ_SENT == ppp->lcp_state)
				{
					lcp_send_configure_request(ppp, 1);
				}  else if (PPP_LCP_STATE_ACK_RCVD == ppp->lcp_state)
				{
						lcp_send_configure_request(ppp, 1);
				}
			}
			else
			{
#if defined(NETWORK_VERBOSE_PPP_LCP)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
				{
					PUTS("LCP: Stale or unsolicited CONFIG NAK\r\n");
				}
#endif
			}
			break;

		case PPP_CODE_CONFIG_REJ:
#if defined(NETWORK_VERBOSE_PPP_LCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
			{
				PRINTF("LCP CONFIG REJECT identifier = 0x%04x, length=%d\r\n", identifier, length);
			}
#endif
			if (PPP_LCP_STATE_CLOSED == ppp->lcp_state)
			{
				lcp_send_terminate_ack(ppp, 0); // Unsolicited Terminate ACK.
			}
			else if (identifier == ppp->lcp_id)
			{
				ppp->retry_count = 0;
				lcp_process_config_ACK_NAK_options(ppp, code, packet + 4, length - 4, identifier);
				lcp_send_configure_request(ppp, 1);
			}
			break;

		case PPP_CODE_TERMINATE_REQ:
#if defined(NETWORK_VERBOSE_PPP_LCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
			{
				PRINTF("LCP TERMINATE REQUEST identifier = 0x%04x, length=%d\r\n", identifier, length);
			}
#endif
#if 0
			if ((PPP_LCP_STATE_INITIAL != ppp->lcp_state) && (PPP_LCP_STATE_STARTING != ppp->lcp_state))
			{
				lcp_send_terminate_ack(ppp, identifier);

			}

			if (PPP_LCP_STATE_OPENED == ppp->lcp_state)
			{
				lcp_send_terminate_ack(ppp, identifier);
				lcp_goto_state(ppp, PPP_LCP_STATE_CLOSED);
				ppp->retry_count = 0;
			} else if ((PPP_LCP_STATE_ACK_SENT == ppp->lcp_state) && (PPP_LCP_STATE_ACK_RCVD == ppp->lcp_state))
			{
				lcp_send_terminate_ack(ppp, identifier);
				//lcp_goto_state(ppp, PPP_LCP_STATE_REQ_SENT); // According to RFC 1548 we should do this, but why????
				// Try this instead:
				lcp_goto_state(ppp, PPP_LCP_STATE_CLOSED);
			}
#else
			// Perhaps just hang up if the other side wants to terminate......
			lcp_send_terminate_ack(ppp, identifier);
			ppp->retry_count = 0;
			lcp_goto_state(ppp, PPP_LCP_STATE_CLOSED);

#endif
			break;

		case PPP_CODE_TERMINATE_ACK:
#if defined(NETWORK_VERBOSE_PPP_LCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
			{
				PRINTF("LCP TERMINATE ACK identifier = 0x%04x, length=%d\r\n", identifier, length);
			}
#endif
			lcp_goto_state(ppp, PPP_LCP_STATE_CLOSED); // This may not be correct in all states.....
			break;

		case PPP_CODE_CODE_REJ:
#if defined(NETWORK_VERBOSE_PPP_LCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
			{
				PRINTF("LCP CODE REJECT identifier = 0x%04x, length=%d\r\n", identifier, length);
			}
#endif
			break;

		case PPP_CODE_PROTO_REJ:
#if defined(NETWORK_VERBOSE_PPP_LCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
			{
				PRINTF("LCP PROTOCOL REJECT identifier = 0x%04x, length=%d\r\n", identifier, length);
			}
#endif
			break;

		case PPP_CODE_ECHO_REQ:
#if defined(NETWORK_VERBOSE_PPP_LCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
			{
				PRINTF("LCP ECHO REQUEST identifier = 0x%04x, length=%d\r\n", identifier, length);
			}
#endif

			if ((PPP_LCP_STATE_OPENED == ppp->lcp_state) && (8 <= length))
			{
				lcp_send_echo_reply(ppp, identifier, packet + 8, length - 8);
			}
			break;

		case PPP_CODE_ECHO_REPLY:
#if defined(NETWORK_VERBOSE_PPP_LCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
			{
				PRINTF("LCP ECHO REPLY identifier = 0x%04x, length=%d\r\n", identifier, length);
			}
			ppp->echo_requests_sent = 0;
#endif
			break;

		case PPP_CODE_DISCARD:
#if defined(NETWORK_VERBOSE_PPP_LCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
			{
				PUTS("LCP DISCARD\r\n");
			}
#endif
			// Do nothing here.
			break;

		default:
#if defined(NETWORK_VERBOSE_PPP_LCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
			{
				PUTS("???\r\n");
			}
#endif
			break;
	}
}

// -------------------------- RFC 1548 ------------------------------
// RCR                    TO+
// +--sta-->+             +------->+
// |        |             |        |
// +-------+      |   RTA +-------+      | Close +-------+
// |       |<-----+<------|       |<-str-+<------|       |
// |Closed |              |Closing|              |Opened |
// |       | Open         |       |              |       |
// |       |------+       |       |              |       |
// +-------+      |       +-------+              +-------+
//        |                                ^
//        |                                |
//        |         +-sca----------------->+
//        |         |                      ^
// RCN,TO+ V    RCR+ |     RCR-         RCA |    RCN,TO+
// +------->+         |   +------->+         |   +--scr-->+
// |        |         |   |        |         |   |        |
// +-------+      |   TO+ +-------+      |       +-------+      |
// |       |<-scr-+<------|       |<-scn-+       |       |<-----+
// | Req-  |              | Ack-  |              | Ack-  |
// | Sent  | RCA          | Rcvd  |              | Sent  |
// +-scn->|       |------------->|       |       +-sca->|       |
// |      +-------+              +-------+       |      +-------+
// |   RCR- |   | RCR+                           |   RCR+ |   | RCR-
// |        |   +------------------------------->+<-------+   |
// |        |                                                 |
// +<-------+<------------------------------------------------+
//
void ppp_lcp_process_event(ppp_state_t *ppp, uint8_t event)
{
#if defined(NETWORK_VERBOSE_PPP_LCP)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_LCP))
	{
		PRINTF("%s(ppp, %u)\r\n", __FUNCTION__, event);
	}
#endif

	switch(event)
	{
		case PPP_LCP_EVENT_DOWN:
			if ((PPP_LCP_STATE_CLOSING == ppp->lcp_state) || (PPP_LCP_STATE_CLOSED == ppp->lcp_state))
			{
				lcp_goto_state(ppp, PPP_LCP_STATE_INITIAL);
			}
			else if ((PPP_LCP_STATE_INITIAL != ppp->lcp_state) && (PPP_LCP_STATE_STARTING != ppp->lcp_state))
			{
				lcp_goto_state(ppp, PPP_LCP_STATE_STARTING);
			}
			break;

		case PPP_LCP_EVENT_UP:
			if (PPP_LCP_STATE_INITIAL == ppp->lcp_state)
			{
				lcp_goto_state(ppp, PPP_LCP_STATE_CLOSED);
			} else if (PPP_LCP_STATE_STARTING == ppp->lcp_state)
			{
				lcp_send_configure_request(ppp, 1);
			}
			break;

		case PPP_LCP_EVENT_OPEN:
			if (PPP_LCP_STATE_INITIAL == ppp->lcp_state)
			{
				lcp_goto_state(ppp, PPP_LCP_STATE_STARTING);
			} else if (PPP_LCP_STATE_CLOSED == ppp->lcp_state)
			{
				lcp_send_configure_request(ppp, 1);
			}
			break;

		case PPP_LCP_EVENT_CLOSE:
			if (PPP_LCP_STATE_STARTING == ppp->lcp_state)
			{
				lcp_goto_state(ppp, PPP_LCP_STATE_INITIAL);
			} else if (PPP_LCP_STATE_STOPPING == ppp->lcp_state)
			{
				lcp_goto_state(ppp, PPP_LCP_STATE_CLOSING);
			} else if (PPP_LCP_STATE_STOPPED == ppp->lcp_state)
			{
				// Should it rather be a lcp_send_terminate_request(ppp_state_t *ppp) ?????
				lcp_goto_state(ppp, PPP_LCP_STATE_CLOSED);
				ppp->retry_count = 0;
			} else if ((PPP_LCP_STATE_REQ_SENT == ppp->lcp_state) || (PPP_LCP_STATE_ACK_RCVD == ppp->lcp_state) ||
					   (PPP_LCP_STATE_ACK_SENT == ppp->lcp_state) || (PPP_LCP_STATE_OPENED == ppp->lcp_state))
			{
				lcp_send_terminate_request(ppp);
			}
			break;

		case PPP_LCP_EVENT_AUTH_FAIL:
			lcp_send_terminate_request(ppp);
			break;

		default:
			break;
	}
}

void ppp_lcp_periodic(ppp_state_t *ppp)
{
	char *str;
	OS_SYS_Time now = OS_SYS_GET_TIME_TICKS();

	if ((now - ppp->timeout_start) > OS_SYS_MS_TO_TICKS(ppp->restart_timer_timeout_ms))
	{
		// Timeout has expired, take appropriate action.

		if (PPP_LCP_STATE_REQ_SENT == ppp->lcp_state)
		{
			// Attempt to resend the configure request.
			lcp_send_configure_request(ppp, 0);
		} else if (PPP_LCP_STATE_CLOSING == ppp->lcp_state)
		{
			// Attempt to resend the terminate request.
			lcp_send_terminate_request(ppp);
		}
	}

	if ((now - ppp->receiver_idle_timeout_start) > OS_SYS_MS_TO_TICKS(ppp->idle_timeout_ms))
	{
		if (PPP_MAX_UNANSWERED_ECHO_REQUESTS > ppp->echo_requests_sent)
		{
			str = "LCP Echo Request\r\n";
			lcp_send_echo_request(ppp, (uint8_t)(0xFF & NETWORK_RANDOM()), (uint8_t *)str, (unsigned int)strlen(str));
			ppp->idle_timeout_ms += (PPP_DEFAULT_IDLE_TIMEOUT_MS) / 5;
		}
		else
		{
			PUTS("PPP:LCP Peer is not responding, proceeding to terminate the connection.\r\n");
			// We have exhausted all our attempts to talk to the other end, and it is not responding.
			// Try to terminate the connection gracefully (i.e. send terminate requests before just hanging up.
			lcp_send_terminate_request(ppp);
			// Just set this timeout to something longer and let the retransmission mechanism (above) close the connection.
			ppp->idle_timeout_ms += PPP_DEFAULT_IDLE_TIMEOUT_MS;
		}
	}
}
#endif /* NETWORK_PPP_SUPPORTED */

/*
* ppp_ipv6cp.c
*
*  Created on: Oct 22, 2023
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

#if defined(NETWORK_PPP_SUPPORTED) && defined(NETWORK_IPV6_SUPPORTED)

#include <string.h>
#include <alloca.h>
#include <printing.h>

#define PPP_IPV6CP_STATE_INITIAL PPP_LCP_STATE_INITIAL
#define PPP_IPV6CP_STATE_REQ_SENT PPP_LCP_STATE_REQ_SENT
#define PPP_IPV6CP_STATE_ESTABLISHED PPP_LCP_STATE_OPENED
#define PPP_IPV6CP_STATE_CLOSED PPP_LCP_STATE_CLOSED

static void ipv6cp_send_configure_request(ppp_state_t *ppp)
{
	int i;

#if defined(NETWORK_VERBOSE_PPP_IPV6)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
	{
		PRINTF("%s(ppp)\r\n", __FUNCTION__);
	}
#endif

	if ((PPP_IPV6CP_STATE_REQ_SENT != ppp->ipv6cp_state) || (0 == ppp->ipv6cp_retry_count))
	{
		ppp->ipv6cp_retry_count = ppp->max_configure;
		ppp->ipv6cp_id++;
	}
	else
	{
		if (0 != ppp->ipv6cp_retry_count)
		{
			ppp->ipv6cp_retry_count--;
		}
	}

	ppp_output_frame_start(ppp, PPP_PROTOCOL_IPV6CP);
	ppp_output_ncp_packet_header(ppp, PPP_CODE_CONFIG_REQ, ppp->ipv6cp_id, 10 + 4);
	ppp_output_byte(ppp, PPP_IPV6CP_OPTION_INTERFACE_ID);
	ppp_output_byte(ppp, 10);
	for (i = 0; i < 8; i++)
	{
		ppp_output_byte(ppp, ppp->our_interface_id[i]);
	}
	ppp_output_frame_end(ppp);

	ppp->ipv6cp_timeout_start = OS_SYS_GET_TIME_TICKS();
	ppp->ipv6cp_state = PPP_IPV6CP_STATE_REQ_SENT;
}

static void ipv6cp_process_config_options(ppp_state_t *ppp, uint8_t *options, uint16_t options_length, uint8_t identifier)
{
	uint8_t *p = options;
	uint8_t option_type;
	uint8_t option_length;
	uint16_t option_count = 0;
	uint16_t cnt = 0;
	uint16_t acks =0;
	uint16_t nacks =0;
	uint8_t *rec;	// Record of ACK/NAK/Reject.

	while(p < (options + options_length))
	{
		p += p[1];
		option_count++;
	}

	rec = alloca(option_count);
	memset(rec, PPP_CODE_CONFIG_REJ, option_count);

	p = options;

#if defined(NETWORK_VERBOSE_PPP_IPV6)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
	{
		PRINTF("option count = %d\r\n", option_count);
	}
#endif

	while(p < (options + options_length))
	{
		option_type = p[0];
		option_length = p[1];
#if defined(NETWORK_VERBOSE_PPP_IPV6)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
		{
			PRINTF("IPv6CP CONFIG OPTION type=%d length = %d : ", option_type, option_length);
		}
#endif
		switch(option_type)
		{
			case PPP_IPV6CP_OPTION_INTERFACE_ID:
#if defined(NETWORK_VERBOSE_PPP_IPV6)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
				{
					PUTS("IPv6CP OPTION INTERFACE IDENTIFIER:\r\n");
					HEXDUMP(p + 2, option_length - 2);
				}
#endif
				if (10 == option_length)
				{
					memcpy(ppp->peer_interface_id, p + 2, 8);
					rec[cnt] = PPP_CODE_CONFIG_ACK;
					acks++;
				}
				/* // This may not be a valid possibility.
				else if (8 == option_length)
				{
					ppp->peer_interface_id[0] = 0;
					ppp->peer_interface_id[1] = 0;
					memcpy(ppp->peer_interface_id + 2 , p + 2, 6);
					rec[cnt] = PPP_CODE_CONFIG_ACK;
					acks++;
				}
				*/
				else
				{
					rec[cnt] = PPP_CODE_CONFIG_NAK;
					nacks++;
				}
				break;

			default:
				break;
		}
		p += option_length;
		cnt++;
	}

	if (option_count == acks)
	{
		ncp_send_config_response(ppp, PPP_PROTOCOL_IPV6CP, options, options_length, identifier, PPP_CODE_CONFIG_ACK, rec);
		//if (PPP_IPV6CP_STATE_ESTABLISHED != ppp->ipv6cp_state)
		//{
		//	ipv6cp_send_configure_request(ppp);
		//}
	}
	else
	{
		if (0 != nacks)
		{
			ncp_send_config_response(ppp, PPP_PROTOCOL_IPV6CP, options, options_length, identifier, PPP_CODE_CONFIG_NAK, rec);
		}

		if (option_count > (acks + nacks))
		{
			ncp_send_config_response(ppp, PPP_PROTOCOL_IPV6CP, options, options_length, identifier, PPP_CODE_CONFIG_REJ, rec);
		}
	}
}

static void ipv6cp_process_config_ACK_NAK_options(ppp_state_t *ppp, uint8_t code, uint8_t *options, uint16_t options_length, uint8_t identifier)
{
	uint8_t *p = options;
	uint8_t option_type;
	uint8_t option_length;
	int i;
	uint8_t b;

	while(p < (options + options_length))
	{
		option_type = p[0];
		option_length = p[1];

#if defined(NETWORK_VERBOSE_PPP_IPV6)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
		{
			PRINTF("IPv6CP CONFIG ACK/NAK OPTION type=%d length = %d : ", option_type, option_length);
		}
#endif

		switch(option_type)
		{

			case PPP_IPV6CP_OPTION_INTERFACE_ID:
#if defined(NETWORK_VERBOSE_PPP_IPV6)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
				{
					PUTS("IPv6CP OPTION INTERFACE IDENTIFIER:\r\n");
					HEXDUMP(p + 2, option_length - 2);
				}
#endif
				if (10 == option_length)
				{
					b = 0;
					for (i = 0; i < 8; i++)
					{
						ppp->our_interface_id[i] = p[i + 2];
						b |= p[i + 2];
					}

					if ((0 == b) || (PPP_CODE_CONFIG_ACK != code))
					{
						ipv6cp_send_configure_request(ppp);

					} else // if (PPP_CODE_CONFIG_ACK == code)
					{
						ppp_handle_transition_event(ppp, PPP_EVENT_IPV6CP_UP);
						ppp->ipv6cp_state = PPP_IPV6CP_STATE_ESTABLISHED;
					}

				}
				break;

			default:
				break;
		}
		p += option_length;
	}
}

void ppp_process_ipv6cp_packet(ppp_state_t *ppp, uint8_t *packet)
{
	uint8_t code = packet[0];
	uint8_t identifier = packet[1];
	uint16_t length = (256 * packet[2]) + packet[3];

#if defined(NETWORK_VERBOSE_PPP_IPV6)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
	{
		PRINTF("%s code = %u id = %u length = %u state=%u ipv6_id = %u\r\n", __FUNCTION__, code, identifier, length, ppp->ipv6cp_state, ppp->ipv6cp_id);
		HEXDUMP(packet, length);
	}
#endif

	switch(code)
	{
		case PPP_CODE_CONFIG_REQ:
#if defined(NETWORK_VERBOSE_PPP_IPV6)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
			{
				PUTS("IPv6CP Config Request.\r\n");
			}
#endif
			ipv6cp_process_config_options(ppp, packet + 4, length - 4, identifier);
			break;

		case PPP_CODE_CONFIG_ACK:
#if defined(NETWORK_VERBOSE_PPP_IPV6)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
			{
				PUTS("IPv6CP Config ACK.\r\n");
			}
#endif
			if (identifier == ppp->ipv6cp_id)
			{
				ppp->ipv6cp_retry_count = 0;
				ipv6cp_process_config_ACK_NAK_options(ppp, code, packet + 4, length - 4, identifier);
			}
			break;

		case PPP_CODE_CONFIG_NAK:
#if defined(NETWORK_VERBOSE_PPP_IPV6)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
			{
				PUTS("IPv6CP Config NAK.\r\n");
			}
#endif
			if (identifier == ppp->ipv6cp_id)
			{
				ppp->ipv6cp_retry_count = 0;
				ipv6cp_process_config_ACK_NAK_options(ppp, code, packet + 4, length - 4, identifier);
			}
			break;

		case PPP_CODE_CONFIG_REJ:
#if defined(NETWORK_VERBOSE_PPP_IPV6)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
			{
				PUTS("IPv6CP Config Reject.\r\n");
			}
#endif
			if (identifier == ppp->ipv6cp_id)
			{
				ppp->ipv6cp_retry_count = 0;
			}
			break;

		case PPP_CODE_TERMINATE_REQ:
#if defined(NETWORK_VERBOSE_PPP_IPV6)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
			{
				PUTS("IPv6CP Terminate Request.\r\n");
			}
#endif
			ppp_ncp_send_terminate_ack(ppp, PPP_PROTOCOL_IPV6CP, identifier);
			ppp_handle_transition_event(ppp, PPP_EVENT_IPV6CP_DOWN);
			ppp->ipv6cp_state = PPP_IPV6CP_STATE_CLOSED;
			break;

		case PPP_CODE_TERMINATE_ACK:
#if defined(NETWORK_VERBOSE_PPP_IPV6)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
			{
				PUTS("IPv6CP Terminate ACK.\r\n");
			}
#endif
			if (identifier == ppp->ipv6cp_id) // Apparently we have sent a terminate request.....
			{
				ppp_handle_transition_event(ppp, PPP_EVENT_IPV6CP_DOWN);
				ppp->ipv6cp_state = PPP_IPV6CP_STATE_CLOSED;
			}
			break;

		case PPP_CODE_CODE_REJ:
#if defined(NETWORK_VERBOSE_PPP_IPV6)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV6))
			{
				PUTS("IPv6CP Code Reject.\r\n");
			}
#endif
			break;
		default:
			break;
	}
}

void ppp_ipv6cp_periodic(ppp_state_t *ppp)
{
	int i;
	uint8_t b = 0;
	OS_SYS_Time now;

	if (PPP_IPV6CP_STATE_INITIAL == ppp->ipv6cp_state)
	{
			ipv6cp_send_configure_request(ppp);
	}
	else if (PPP_IPV6CP_STATE_REQ_SENT == ppp->ipv6cp_state)
	{
		now = OS_SYS_GET_TIME_TICKS();

		if ((now - ppp->ipv6cp_timeout_start) > OS_SYS_MS_TO_TICKS(ppp->restart_timer_timeout_ms)) 	// Timeout has expired, take appropriate action.
		{
			for (i = 0; i < 8; i++)
			{
				b |= ppp->our_interface_id[i];
			}

			if ((0 == b) && (0 < ppp->ipv6cp_retry_count))
			{
				ipv6cp_send_configure_request(ppp);
			}
		}
	}
}
#endif /* defined(NETWORK_PPP_SUPPORTED) && defined(NETWORK_IPV6_SUPPORTED) */

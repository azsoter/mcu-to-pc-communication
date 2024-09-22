/*
* ppp_ipcp.c
*
*  Created on: Oct 17, 2023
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


#include <ppp.h>

#if defined(NETWORK_PPP_SUPPORTED)  && defined(NETWORK_IPV4_SUPPORTED)

#include <string.h>
#include <alloca.h>
#include <printing.h>

#define PPP_IPCP_STATE_INITIAL PPP_LCP_STATE_INITIAL
#define PPP_IPCP_STATE_REQ_SENT PPP_LCP_STATE_REQ_SENT
#define PPP_IPCP_STATE_ESTABLISHED PPP_LCP_STATE_OPENED
#define PPP_IPCP_STATE_CLOSED PPP_LCP_STATE_CLOSED

static void ipcp_send_configure_request(ppp_state_t *ppp)
{
	uint16_t length;
#if defined(NETWORK_VERBOSE_PPP_IPV4)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
	{
		PRINTF("%s(ppp)\r\n", __FUNCTION__);
	}
#endif

	if ((PPP_IPCP_STATE_REQ_SENT != ppp->ipcp_state) || (0 == ppp->ipcp_retry_count))
	{
		ppp->ipcp_retry_count = ppp->max_configure;
		ppp->ipcp_id++;
	}
	else
	{
		if (0 != ppp->ipcp_retry_count)
		{
			ppp->ipcp_retry_count--;
		}
	}

	length = 6 + 4;

#if defined(NETWORK_DNS_SUPPORT)
	if (DUMMY_IP4_ADDRESS != ppp->primary_dns)
	{
		length += 6;
	}

	if (DUMMY_IP4_ADDRESS != ppp->secondary_dns)
	{
		length += 6;
	}
#endif

	ppp_output_frame_start(ppp, PPP_PROTOCOL_IPCP);
	ppp_output_ncp_packet_header(ppp, PPP_CODE_CONFIG_REQ, ppp->ipcp_id, length);
	ppp_output_byte(ppp, PPP_IPCP_OPTION_IP_ADDRESS);
	ppp_output_byte(ppp, 6);
	ppp_output_dword(ppp, ppp->our_ipv4);

#if defined(NETWORK_DNS_SUPPORT)
	if (DUMMY_IP4_ADDRESS != ppp->primary_dns)
	{
		ppp_output_byte(ppp, PPP_IPCP_OPTION_PRIMARY_DNS);
		ppp_output_byte(ppp, 6);
		ppp_output_dword(ppp, ppp->primary_dns);
	}

	if (DUMMY_IP4_ADDRESS != ppp->secondary_dns)
	{
		ppp_output_byte(ppp, PPP_IPCP_OPTION_SECONDARY_DNS);
		ppp_output_byte(ppp, 6);
		ppp_output_dword(ppp, ppp->secondary_dns);
	}
#endif // NETWORK_DNS_SUPPORT

	ppp_output_frame_end(ppp);

	ppp->ipcp_timeout_start = OS_SYS_GET_TIME_TICKS();
	ppp->ipcp_state = PPP_IPCP_STATE_REQ_SENT;
}

static void ipcp_process_reject_options(ppp_state_t *ppp, uint8_t *options, uint16_t options_length, uint8_t identifier)
{
	uint8_t *p = options;
	uint8_t option_type;
	uint8_t option_length;

	while(p < (options + options_length))
	{
		option_type = p[0];
		option_length = p[1];
#if defined(NETWORK_VERBOSE_PPP_IPV4)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
		{
			PRINTF("IPCP REJECT OPTION type=%d length = %d : ", option_type, option_length);
		}
#endif
		switch(option_type)
		{
#if defined(NETWORK_DNS_SUPPORT)
		case PPP_IPCP_OPTION_PRIMARY_DNS:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
			// Peer wants us to supply primary DNS server address.
			// Don't ACK/NAK, just let it be rejected.
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
			{
				PRINTF("IPCP Rejected OPTION PRIMARY DNS %u.%u.%u.%u\r\n", p[2], p[3], p[4], p[5]);
			}
#endif
			ppp->primary_dns = DUMMY_IP4_ADDRESS;
			break;

		case PPP_IPCP_OPTION_SECONDARY_DNS:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
			// Peer wants us to supply secondary DNS server address.
			// Don't ACK/NAK, just let it be rejected.
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
			{
				PRINTF("IPCP Rejected OPTION SECONDARY DNS %u.%u.%u.%u\r\n", p[2], p[3], p[4], p[5]);
			}
#endif
			ppp->secondary_dns = DUMMY_IP4_ADDRESS;
			break;
#endif // NETWORK_DNS_SUPPORT
		default:
			break;
		}
		p += option_length;
	}
}

static void ipcp_process_config_options(ppp_state_t *ppp, uint8_t *options, uint16_t options_length, uint8_t identifier)
{
	uint8_t *p = options;
	uint8_t option_type;
	uint8_t option_length;
	uint32_t ip_address;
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

#if defined(NETWORK_VERBOSE_PPP_IPV4)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
	{
		PRINTF("option count = %d\r\n", option_count);
	}
#endif

	while(p < (options + options_length))
	{
		option_type = p[0];
		option_length = p[1];
#if defined(NETWORK_VERBOSE_PPP_IPV4)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
		{
			PRINTF("IPCP CONFIG OPTION type=%d length = %d : ", option_type, option_length);
		}
#endif
		switch(option_type)
		{
			case PPP_IPCP_OPTION_IP_ADDRESSES:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
				{
					PRINTF("IPCP OPTION IP ADDRESSES %u.%u.%u.%u %u.%u.%u.%u\r\n", p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9]);
				}
#endif
				break;

			case PPP_IPCP_OPTION_COMPRESSION:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
				{
					PUTS("IPCP OPTION COMPRESSION\r\n");
				}
#endif
				//rec[cnt] = PPP_CODE_CONFIG_NAK;
				//nacks++;
				break;

			case PPP_IPCP_OPTION_IP_ADDRESS:
				ip_address = 0x1000000 * p[2] + 0x10000 * p[3] + 0x100 * p[4] + p[5];
#if defined(NETWORK_VERBOSE_PPP_IPV4)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
				{
					PRINTF("IPCP OPTION IP ADDRESS %u.%u.%u.%u\r\n", p[2], p[3], p[4], p[5]);
				}
#endif
				if (0 == ip_address)
				{
					rec[cnt] = PPP_CODE_CONFIG_NAK;
					nacks++;
				}
				else
				{
					ipcp_send_configure_request(ppp);
					ppp->peer_ipv4 = ip_address;
					rec[cnt] = PPP_CODE_CONFIG_ACK;
					acks++;
				}
				break;

			case PPP_IPCP_OPTION_PRIMARY_DNS:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
				// Peer wants us to supply primary DNS server address.
				// Don't ACK/NAK, just let it be rejected.
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
				{
					PRINTF("IPCP OPTION PRIMARY DNS %u.%u.%u.%u\r\n", p[2], p[3], p[4], p[5]);
				}
#endif
				break;

			case PPP_IPCP_OPTION_SECONDARY_DNS:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
				// Peer wants us to supply secondary DNS server address.
				// Don't ACK/NAK, just let it be rejected.
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
				{
					PRINTF("IPCP OPTION SECONDARY DNS %u.%u.%u.%u\r\n", p[2], p[3], p[4], p[5]);
				}
#endif
				break;

			default:
				break;
		}
		p += option_length;
		cnt++;
	}

	if (option_count == acks)
	{
		ncp_send_config_response(ppp, PPP_PROTOCOL_IPCP, options, options_length, identifier, PPP_CODE_CONFIG_ACK, rec);
	}
	else
	{
		if (0 != nacks)
		{
			ncp_send_config_response(ppp, PPP_PROTOCOL_IPCP, options, options_length, identifier, PPP_CODE_CONFIG_NAK, rec);
		}

		if (option_count > (acks + nacks))
		{
			ncp_send_config_response(ppp, PPP_PROTOCOL_IPCP, options, options_length, identifier, PPP_CODE_CONFIG_REJ, rec);
		}
	}
}

static void ipcp_process_config_ACK_NAK_options(ppp_state_t *ppp, uint8_t code, uint8_t *options, uint16_t options_length, uint8_t identifier)
{
	uint8_t *p = options;
	uint8_t option_type;
	uint8_t option_length;
	uint32_t ip_address;
	int needs_reconfigure = 0;

	while(p < (options + options_length))
	{
		option_type = p[0];
		option_length = p[1];
#if defined(NETWORK_VERBOSE_PPP_IPV4)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
		{
			PRINTF("IPCP CONFIG ACK/NAK OPTION type=%d length = %d : ", option_type, option_length);
		}
#endif
		switch(option_type)
		{
			case PPP_IPCP_OPTION_IP_ADDRESSES:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
				{
					PRINTF("IPCP OPTION IP ADDRESSES %u.%u.%u.%u %u.%u.%u.%u\r\n", p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9]);
				}
#endif
				break;

			case PPP_IPCP_OPTION_COMPRESSION:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
				{
					PUTS("IPCP OPTION COMPRESSION\r\n");
				}
#endif
				break;

			case PPP_IPCP_OPTION_IP_ADDRESS:
				ip_address = 0x1000000 * p[2] + 0x10000 * p[3] + 0x100 * p[4] + p[5];
#if defined(NETWORK_VERBOSE_PPP_IPV4)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
				{
					PRINTF("IPCP OPTION IP ADDRESS %u.%u.%u.%u\r\n", p[2], p[3], p[4], p[5]);
				}
#endif
				ppp->our_ipv4 = ip_address;
				if ((0 == ip_address) || (PPP_CODE_CONFIG_ACK != code))
				{
					needs_reconfigure = 1;
				} else // if (PPP_CODE_CONFIG_ACK == code)
				{
					ppp_handle_transition_event(ppp, PPP_EVENT_IPCP_UP);
					ppp->ipcp_state = PPP_IPCP_STATE_ESTABLISHED;
				}
				break;

#if defined(NETWORK_DNS_SUPPORT)
			case PPP_IPCP_OPTION_PRIMARY_DNS:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
				{
					PRINTF("IPCP OPTION PRIMARY DNS %u.%u.%u.%u\r\n", p[2], p[3], p[4], p[5]);
				}
#endif
				if (PPP_CODE_CONFIG_NAK == code)
				{
					ppp->primary_dns = IP4_ADDRESS(p[2], p[3], p[4], p[5]);
					needs_reconfigure = 1;
				}
				break;

			case PPP_IPCP_OPTION_SECONDARY_DNS:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
				{
					PRINTF("IPCP OPTION SECONDARY DNS %u.%u.%u.%u\r\n", p[2], p[3], p[4], p[5]);
				}
#endif
				if (PPP_CODE_CONFIG_NAK == code)
				{
					ppp->secondary_dns = IP4_ADDRESS(p[2], p[3], p[4], p[5]);
					needs_reconfigure = 1;
				}
				break;
#endif // NETWORK_DNS_SUPPORT

			default:
				break;
		}
		p += option_length;
	}

	if (needs_reconfigure)
	{
		ipcp_send_configure_request(ppp);
	}
}

void ppp_process_ipcp_packet(ppp_state_t *ppp, uint8_t *packet)
{
	uint8_t code = packet[0];
	uint8_t identifier = packet[1];
	uint16_t length = (256 * packet[2]) + packet[3];

#if defined(NETWORK_VERBOSE_PPP_IPV4)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
	{
		PRINTF("%s code = %u id = %u length = %u state=%u. ipcp_id = %u\r\n", __FUNCTION__, code, identifier, length, ppp->ipcp_state, ppp->ipcp_id);
	}
#endif

	switch(code)
	{
		case PPP_CODE_CONFIG_REQ:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
			{
				PUTS("IPCP Config Request.\r\n");
			}
#endif
			ipcp_process_config_options(ppp, packet + 4, length - 4, identifier);
			break;

		case PPP_CODE_CONFIG_ACK:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
			{
				PUTS("IPCP Config ACK.\r\n");
			}
#endif
			if (identifier == ppp->ipcp_id)
			{
				ipcp_process_config_ACK_NAK_options(ppp, code, packet + 4, length - 4, identifier);
			}
			break;

		case PPP_CODE_CONFIG_NAK:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
			{
				PUTS("IPCP Config NAK.\r\n");
			}
#endif
			if (identifier == ppp->ipcp_id)
			{
				ipcp_process_config_ACK_NAK_options(ppp, code, packet + 4, length - 4, identifier);
			}
			break;

		case PPP_CODE_CONFIG_REJ:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
			{
				PUTS("IPCP Config Reject.\r\n");
			}
#endif
			ipcp_process_reject_options(ppp, packet + 4, length - 4, identifier);
			break;

		case PPP_CODE_TERMINATE_REQ:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
			{
				PUTS("IPCP Terminate Request.\r\n");
			}
#endif
			ppp_ncp_send_terminate_ack(ppp, PPP_PROTOCOL_IPCP, identifier);
			ppp_handle_transition_event(ppp, PPP_EVENT_IPCP_DOWN);
			ppp->ipcp_state = PPP_IPCP_STATE_CLOSED;
			break;

		case PPP_CODE_TERMINATE_ACK:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
			{
				PUTS("IPCP Terminate ACK.\r\n");
			}
#endif
			if (identifier == ppp->ipcp_id) // Apparently we have sent a terminate request.....
			{
				ppp_handle_transition_event(ppp, PPP_EVENT_IPCP_DOWN);
				ppp->ipcp_state = PPP_IPCP_STATE_CLOSED;
			}
			break;
		case PPP_CODE_CODE_REJ:
#if defined(NETWORK_VERBOSE_PPP_IPV4)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_IPV4))
			{
				PUTS("IPCP Code Reject.\r\n");
			}
#endif
			break;
		default:
			break;
	}
}

void ppp_ipcp_periodic(ppp_state_t *ppp)
{
	OS_SYS_Time now;

	if (PPP_IPCP_STATE_INITIAL == ppp->ipcp_state)
	{
		ipcp_send_configure_request(ppp);
	}
	else if (PPP_IPCP_STATE_REQ_SENT == ppp->ipcp_state)
	{
		now = OS_SYS_GET_TIME_TICKS();

		if ((now - ppp->ipcp_timeout_start) > OS_SYS_MS_TO_TICKS(ppp->restart_timer_timeout_ms)) // Timeout has expired, take appropriate action.
		{
			if ((0 == ppp->our_ipv4) && (0 < ppp->ipcp_retry_count))
			{
				ipcp_send_configure_request(ppp);
			}
		}
	}
}
#endif /* defined(NETWORK_PPP_SUPPORTED)  && defined(NETWORK_IPV4_SUPPORTED) */

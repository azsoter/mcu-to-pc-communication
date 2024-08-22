/*
* ppp_pap.c
*
*  Created on: Oct 29, 2023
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
#include <ppp_interface.h>
#if defined(NETWORK_PPP_SUPPORTED)
#include <string.h>
#include <alloca.h>
#include <printing.h>


static int ppp_pap_send_auth_request(ppp_state_t *ppp)
{
	int length;
	const char *my_name = ppp_auth_my_name(PPP_PROTOCOL_PAP, 0);
	const char *secret = ppp_auth_secret(PPP_PROTOCOL_PAP, 0, my_name);

	if ((0 == my_name) || (0 == secret))
	{
		return -1;
	}

	ppp->auth_id++;

#if defined(NETWORK_VERBOSE_PPP_AUTH)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
	{
		PUTS("PAP Sending Authentication request.\r\n");
	}
#endif

	length = 4 + strlen(my_name) + strlen(secret) + 2;
	ppp_output_frame_start(ppp, PPP_PROTOCOL_PAP);
	ppp_output_ncp_packet_header(ppp, PPP_PAP_AUTHENTICATE_REQUEST, ppp->auth_id, length);
	ppp_output_byte(ppp, strlen(my_name));
	ppp_output_bytes(ppp, (uint8_t *)my_name, strlen(my_name));
	ppp_output_byte(ppp, strlen(secret));
	ppp_output_bytes(ppp, (uint8_t *)secret, strlen(secret));
	ppp_output_frame_end(ppp);

	ppp->authentication_timeout_start = OS_SYS_GET_TIME_TICKS();

	return 0;
}

static void ppp_pap_send_auth_response(ppp_state_t *ppp, uint8_t code, uint8_t identifier)
{
	ppp_output_frame_start(ppp, PPP_PROTOCOL_PAP);
	ppp_output_ncp_packet_header(ppp, code, identifier, 4);
	ppp_output_frame_end(ppp);
}

int ppp_check_if_pap_is_possible(ppp_state_t *ppp)
{
	const char *my_name = ppp_auth_my_name(PPP_PROTOCOL_PAP, 0);
	const char *secret = ppp_auth_secret(PPP_PROTOCOL_PAP, 0, my_name);

	if ((0 == my_name) || (0 == secret))
	{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
		{
			PUTS("No credentials for PAP\r\n");
		}
#endif
		return 0;	// Zero means not possible.
	}

	if ((PPP_PROTOCOL_PAP == ppp->we_require_authentication) || (0 == ppp->we_require_authentication))
	{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
		{
			PUTS("It is OK to do PAP.\r\n");
		}
#endif
		return 1;
	}
#if defined(NETWORK_VERBOSE_PPP_AUTH)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
	{
		PRINTF("PAP is not OK, we require a different (%04x) authentication.\r\n", ppp->we_require_authentication);
	}
#endif
	return 0;
}

static int ppp_pap_verify_peer(ppp_state_t *ppp, const char *name, uint8_t name_length, const char *secret, uint8_t secret_length)
{
	char *p;
	const char *s;

	if ((0 == name_length) || (0 == secret_length))
	{
		return 0; // Zero length names or secrets are not allowed.
	}

	p = alloca(name_length + 1);
	memcpy(p, name, name_length);
	p[name_length] = 0;

	s = ppp_auth_secret(PPP_PROTOCOL_PAP, 0, p);

	if (secret_length != strlen(s))
	{
		return 0; // Secret lengths don't match.
	}

	if (0 != strncmp(secret, s, secret_length))
	{
		// The two secrets are not the same;
		return 0;
	}

	return 1;
}

static void ppp_pap_check_auth_finished(ppp_state_t *ppp)
{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
	{
		PRINTF("%s(ppp) pwa = %u, wauth=%u, wra=%04x, pia=%u\r\n",__FUNCTION__,
			ppp->peer_wants_authentication, ppp->we_are_authenticated, ppp->we_require_authentication, ppp->peer_is_authenticated);
	}
#endif

	if (((0 == ppp->peer_wants_authentication) || ppp->we_are_authenticated) && ((0 == ppp->we_require_authentication) || ppp->peer_is_authenticated))
	{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
		{
			PUTS("PAP authentication has succeeded, PPP is ready for networking.\r\n");
		}
#endif
		ppp_handle_transition_event(ppp, PPP_TRANSITION_OPENED);
	}
}

void ppp_process_pap_packet(ppp_state_t *ppp, uint8_t *packet)
{
	uint8_t code = packet[0];
	uint8_t identifier = packet[1];
	uint16_t length = (256 * packet[2]) + packet[3];

#if defined(NETWORK_VERBOSE_PPP_AUTH)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
	{
		PRINTF("%s(ppp, ) code =%u identifier = %u length = %u\r\n", __FUNCTION__, code, identifier, length);
	}
#endif

	switch(code)
	{
		case PPP_PAP_AUTHENTICATE_REQUEST:
#if defined(NETWORK_VERBOSE_PPP_AUTH)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
			{
				PUTS("PAP AUTHENTICATE REQUEST\r\n");
				HEXDUMP(packet, length);
			}
#endif

			if (ppp_pap_verify_peer(ppp, (char *)(packet + 5), packet[4], (char *)(packet + 6 + packet[4]), packet[ 5 + packet[4]]))
			{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
				{
					PUTS("Peer authentication is OK.\r\n");
				}
#endif
				ppp->peer_is_authenticated = 1;
				ppp_pap_send_auth_response(ppp, PPP_PAP_AUTHENTICATE_ACK, identifier);
				ppp_pap_check_auth_finished(ppp);

			}
			else
			{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
				{
					PUTS("Peer authentication has failed.\r\n");
				}
#endif
				ppp->peer_is_authenticated = 0;
				ppp_pap_send_auth_response(ppp, PPP_PAP_AUTHENTICATE_NAK, identifier);
				ppp_lcp_process_event(ppp, PPP_LCP_EVENT_AUTH_FAIL);
			}
			break;

		case PPP_PAP_AUTHENTICATE_ACK:
#if defined(NETWORK_VERBOSE_PPP_AUTH)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
			{
				PUTS("PAP AUTHENTICATE ACK\r\n");
			}
#endif
			if (identifier == ppp->auth_id)
			{
				ppp->we_are_authenticated = 1;
				ppp_pap_check_auth_finished(ppp);
			}
			break;

		case PPP_PAP_AUTHENTICATE_NAK:
#if defined(NETWORK_VERBOSE_PPP_AUTH)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
			{
				PUTS("PAP AUTHENTICATE NAK\r\n");
			}
#endif
			if (identifier == ppp->auth_id)
			{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
				{
					PUTS("PAP authentication has failed, PPP is NOT ready for networking.\r\n");
				}
#endif
				ppp->we_are_authenticated = 0;
				// Not sure what to do here, the other side is supposed to close LCP anyway.........
			}
			break;

		default:
			break;
	}
}

void ppp_pap_periodic(ppp_state_t *ppp)
{
	OS_SYS_Time now = OS_SYS_GET_TIME_TICKS();

	if ((now - ppp->authentication_timeout_start) > OS_SYS_MS_TO_TICKS(ppp->restart_timer_timeout_ms))
	{
		if (0 > ppp_pap_send_auth_request(ppp))
		{
#if defined(NETWORK_VERBOSE_ERROR)
			if (0 != (network_verbose & NETWORK_VERBOSE_ERROR))
			{
				PUTS("Failed to send PAP Authentication request.\r\n");
			}
#endif
			// This really should never happen, we check if we can do PAP before agreeing to it.
			// But if by some weird reason we do end up here, there is very little we can actually do about it.
			// If can't even send the authentication request (e.g. missing secret, etc.) we should bail out.
			ppp_lcp_process_event(ppp, PPP_LCP_EVENT_AUTH_FAIL);
		}
	}
}
#endif // defined(NETWORK_PPP_SUPPORTED)

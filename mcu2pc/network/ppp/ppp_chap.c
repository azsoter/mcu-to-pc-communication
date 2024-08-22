/*
* ppp_chap.c
*
*  Created on: Oct 30, 2023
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
#include <string.h>
#include <md5.h>
#include <printing.h>

int ppp_check_if_chap_is_possible(ppp_state_t *ppp, uint8_t algorithm)
{
	const char *my_name = ppp_auth_my_name(PPP_PROTOCOL_CHAP, 0);
	const char *secret = ppp_auth_secret(PPP_PROTOCOL_CHAP, 0, my_name);

	if (PPP_LCP_CHAP_ALGORITHM_MD5 != algorithm)
	{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
		{
			PRINTF("Unsupported algorithm %02x for CHAP, we can only do MD5.\r\n", algorithm);
		}
#endif
		return 0;	// Zero means not possible.
	}

	if ((0 == my_name) || (0 == secret))
	{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
		{
			PUTS("No credentials for CHAP\r\n");
		}
#endif
		return 0;	// Zero means not possible.
	}

	if ((PPP_PROTOCOL_CHAP == ppp->we_require_authentication) || (0 == ppp->we_require_authentication))
	{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
		{
			PUTS("It is OK to do CHAP.\r\n");
		}
#endif
		return 1;
	}
#if defined(NETWORK_VERBOSE_PPP_AUTH)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
	{
		PRINTF("CHAP is not OK, we require a different (%04x) authentication.\r\n", ppp->we_require_authentication);
	}
#endif
	return 0;
}

void ppp_chap_send_challenge(ppp_state_t *ppp)
{
	int i;
	uint16_t name_length = 0;
	uint16_t length = 4 + 1 + sizeof(ppp->chap_challenge);
	const char *my_name = ppp_auth_my_name(PPP_PROTOCOL_CHAP, 0);

	if (0 != my_name)
	{
		name_length = (uint16_t)strlen(my_name);
	}

	for (i = 0; i < PPP_CHAP_CHALLENGE_DWORDS; i++)
	{
		ppp->chap_challenge[i] = NETWORK_RANDOM();
	}

	length += name_length;

	ppp->auth_id++;

#if defined(NETWORK_VERBOSE_PPP_AUTH)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
	{
		PUTS("Sending CHAP challenge....\r\n");
	}
#endif

	ppp_output_frame_start(ppp, PPP_PROTOCOL_CHAP);
	ppp_output_ncp_packet_header(ppp, PPP_CHAP_CHALLENGE, ppp->auth_id, length);
	ppp_output_byte(ppp, sizeof(ppp->chap_challenge));
	ppp_output_bytes(ppp, (uint8_t *)(ppp->chap_challenge), sizeof(ppp->chap_challenge));

	if (0 != my_name)
	{
		ppp_output_bytes(ppp, (const uint8_t *)my_name, name_length);
	}

	ppp_output_frame_end(ppp);

	ppp->authentication_timeout_start = OS_SYS_GET_TIME_TICKS();
}

void ppp_send_chap_response(ppp_state_t *ppp, uint8_t identifier, const uint8_t *value, uint8_t value_length, const char *name)
{
	uint16_t name_length = 0;
	uint16_t length = 4 + value_length;

	if (0 != name)
	{
		name_length = (uint16_t)strlen(name);
	}

	length += name_length;

	ppp_output_frame_start(ppp, PPP_PROTOCOL_CHAP);
	ppp_output_ncp_packet_header(ppp, PPP_CHAP_RESPONSE, identifier, length);
	ppp_output_byte(ppp, value_length);
	ppp_output_bytes(ppp, value, value_length);
	if (0 != name)
	{
		ppp_output_bytes(ppp, (const uint8_t *)name, name_length);
	}
	ppp_output_frame_end(ppp);
}

void ppp_send_chap_result(ppp_state_t *ppp, uint8_t code, uint8_t identifier, const char *msg)
{
	uint16_t msg_length = 0;
	uint16_t length = 4;

	if (0 != msg)
	{
		msg_length = (uint16_t)strlen(msg);
	}

	length += msg_length;

	ppp_output_frame_start(ppp, PPP_PROTOCOL_CHAP);
	ppp_output_ncp_packet_header(ppp, code, identifier, length);
	if (0 != msg)
	{
		ppp_output_bytes(ppp, (const uint8_t *)msg, msg_length);
	}
	ppp_output_frame_end(ppp);
}

static void ppp_chap_check_auth_finished(ppp_state_t *ppp)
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
			PUTS("CHAP authentication has succeeded, PPP is ready for networking.\r\n");
		}
#endif
		if (PPP_PHASE_AUTHENTICATE == ppp->phase)
		{
			ppp_handle_transition_event(ppp, PPP_TRANSITION_OPENED);
		}
	}
}

void ppp_process_chap_packet(ppp_state_t *ppp, uint8_t *packet)
{
	uint8_t code = packet[0];
	uint8_t identifier = packet[1];
	uint16_t length = (256 * packet[2]) + packet[3];
	const char* my_name;
	const char *secret;
	md5_state_t md5;
	uint8_t digest[16];
	uint16_t peer_name_length;
	uint8_t peer_name[256];	// If we are sent a longer name we just fail........
	const char *failed_msg = "CHAP Authentication failure!";

#if defined(NETWORK_VERBOSE_PPP_AUTH)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
	{
		PRINTF("%s(ppp, ) code =%u identifier = %u length = %u\r\n", __FUNCTION__, code, identifier, length);
		// HEXDUMP(packet, length);
	}
#endif

	if ((PPP_CHAP_CHALLENGE == code) || (PPP_CHAP_RESPONSE == code))
	{
		peer_name_length = length - (5 + packet[4]);
		if (peer_name_length >= sizeof(peer_name))
		{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
			{
				PRINTF("possible problem, peer has sent a very long name (%u bytes), truncating.\r\n", peer_name_length);
			}
#endif
			peer_name_length = sizeof(peer_name) - 1;
		}

		memcpy(peer_name, packet + 5 + packet[4], peer_name_length);
		peer_name[peer_name_length] = 0;
#if defined(NETWORK_VERBOSE_PPP_AUTH)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
		{
			PRINTF("%s Peer Name: \"%s\".\r\n", __FUNCTION__, peer_name);
		}
#endif
	}

	switch(code)
	{
		case PPP_CHAP_CHALLENGE:
#if defined(NETWORK_VERBOSE_PPP_AUTH)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
			{
				PUTS("PPP CHAP CHALLENGE\r\n");
			}
#endif
			my_name = ppp_auth_my_name(PPP_PROTOCOL_CHAP, peer_name);
			secret = ppp_auth_secret(PPP_PROTOCOL_CHAP, peer_name, my_name);

			if (0 == secret)
			{
#if defined(NETWORK_VERBOSE_PPP_ERROR)
				if (0 != (network_verbose & NETWORK_VERBOSE_PPP_ERROR))
				{
					PRINTF("ERROR: %s(ppp, packet) Received CHAP challenge but secret is missing....\r\n", __FUNCTION__);
				}
#endif
				return; // Can't answer the challenge for the lack of a suitable secret, bail out.
			}

			md5_start(&md5);
			md5_add_byte(&md5, identifier);
			md5_add_bytes(&md5, (const uint8_t *)secret, strlen(secret));
			md5_add_bytes(&md5, packet + 5, packet[4]);
			md5_finish(&md5);
			md5_get_digest(&md5, digest);
			ppp_send_chap_response(ppp, identifier, digest, 16, my_name);
			break;

		case PPP_CHAP_RESPONSE:
#if defined(NETWORK_VERBOSE_PPP_AUTH)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
			{
				PUTS("PPP CHAP RESPONSE\r\n");
			}
#endif
			if ((identifier == ppp->auth_id) && (16 == packet[4]))
			{
				my_name = ppp_auth_my_name(PPP_PROTOCOL_CHAP, peer_name);
				secret = ppp_auth_secret(PPP_PROTOCOL_CHAP, peer_name, (const char *)peer_name);

				if (0 != secret)
				{
					// PRINTF("%s Secret = %s\r\n", __FUNCTION__, secret);
					md5_start(&md5);
					md5_add_byte(&md5, identifier);
					md5_add_bytes(&md5, (const uint8_t *)secret, strlen(secret));
					md5_add_bytes(&md5, (uint8_t *)(ppp->chap_challenge), sizeof(ppp->chap_challenge));
					md5_finish(&md5);
					md5_get_digest(&md5, digest);
					if (0 == memcmp(packet + 5, digest, 16))
					{
						ppp_send_chap_result(ppp, PPP_CHAP_SUCCESS, identifier, "CHAP Authentication Success!");
						ppp->peer_is_authenticated = 1;
						ppp->last_authentication_time = OS_SYS_GET_TIME_TICKS();
						ppp->auth_retry_count = ppp->max_configure;
						ppp_chap_check_auth_finished(ppp);
						return;
					}
					else
					{
						failed_msg = "CHAP Authentication failure -- MD5 digests didn't match.";
					}
				}
				else
				{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
					if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
					{
						PUTS("Can't find secret for CHAP\r\n");
					}
#endif
					failed_msg = "CHAP Authentication failure -- no shared secret for peer.";
				}
			}

			ppp->peer_is_authenticated = 0;
			ppp_send_chap_result(ppp, PPP_CHAP_FAILURE, identifier, failed_msg);
			break;

		case PPP_CHAP_SUCCESS:
#if defined(NETWORK_VERBOSE_PPP_AUTH)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
			{
				PUTS("PPP CHAP SUCCESS\r\n");
			}
#endif
			ppp->we_are_authenticated = 1;
			ppp_chap_check_auth_finished(ppp);
			break;

		case PPP_CHAP_FAILURE:
#if defined(NETWORK_VERBOSE_PPP_AUTH)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
			{
				PUTS("PPP CHAP FAILURE\r\n");
			}
#endif
			ppp->we_are_authenticated = 0;
			ppp_lcp_process_event(ppp, PPP_LCP_EVENT_AUTH_FAIL);
			break;

		default:
			break;
	}
}

void ppp_chap_attampt_to_authenticate_peer(ppp_state_t *ppp, OS_SYS_Time now)
{
	if ((now - ppp->authentication_timeout_start) > OS_SYS_MS_TO_TICKS(ppp->restart_timer_timeout_ms))
	{
		if (0 != ppp->auth_retry_count)
		{
			ppp_chap_send_challenge(ppp);
			ppp->auth_retry_count--;
		}
		else
		{
#if defined(NETWORK_VERBOSE_PPP_AUTH)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP_AUTH))
			{
				PUTS("CHAP Authentication has failed, too many retries......\r\n");
			}
#endif
			ppp_lcp_process_event(ppp, PPP_LCP_EVENT_AUTH_FAIL);
		}
	}
}

void ppp_chap_periodic(ppp_state_t *ppp)
{
	OS_SYS_Time now = OS_SYS_GET_TIME_TICKS();

	if (PPP_PHASE_AUTHENTICATE == ppp->phase)
	{
		ppp_chap_attampt_to_authenticate_peer(ppp, now);
	}
	else if (PPP_PHASE_NETWORK == ppp->phase)
	{
		if ((PPP_PROTOCOL_CHAP == ppp->we_require_authentication) && (0 != ppp->chap_reauthentication_period_ms))
		{
			if ((now - ppp->last_authentication_time) > OS_SYS_MS_TO_TICKS(ppp->chap_reauthentication_period_ms))
			{
				ppp_chap_attampt_to_authenticate_peer(ppp, now);
			}
		}
	}
}

#endif // defined(NETWORK_PPP_SUPPORTED)

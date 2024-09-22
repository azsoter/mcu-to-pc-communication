/*
* ppp.c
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

#include <ppp.h>
#include <ppp_interface.h>

#if defined(NETWORK_PPP_SUPPORTED)

#include <string.h>
#include <stdbool.h>
#include <os_sys.h>
#include <serial.h>
#include <printing.h>
#include <debug_reg.h>

#if defined(NETWORK_DNS_SUPPORT)
#include <dns_internal.h>
#include <dns.h>
#endif

// #define INTERNAL_PACKET_TEST 1
#define PPP_VERBOSE_INPUT 0
#define PPP_VERBOSE_OUTPUT 0

//ppp_state_t PPP_State;

void ppp_reset_state(ppp_state_t *ppp)
{
#if defined(PPP_IPV6_INTERFACE_ID) && defined(NETWORK_IPV6_SUPPORTED)
	uint8_t ipv6_interface_id[8] = PPP_IPV6_INTERFACE_ID;
#endif
	ppp->phase = PPP_PHASE_LINK_DEAD;
	ppp->lcp_state = PPP_LCP_STATE_INITIAL;
	ppp->lcp_id = (uint8_t)NETWORK_RANDOM();
	ppp->timeout_start = 0;
	ppp->retry_count = 0;
	ppp->our_accm = 0;
	ppp->peer_accm = PPP_LCP_DEFAULT_ASYNC_MAP;
	ppp->restart_timer_timeout_ms = PPP_RESTART_TIMEOUT_MS;
	ppp->idle_timeout_ms = PPP_DEFAULT_IDLE_TIMEOUT_MS;
	ppp->max_configure = PPP_MAX_CONFIGURE;
	ppp->max_terminate = PPP_MAX_TERMINATE;
	ppp->max_failure = PPP_MAX_FAILURE;
	ppp->echo_requests_sent = 0;
	ppp->our_magic = NETWORK_RANDOM();
	ppp->peer_magic = 0;
	ppp->peer_mru = PPP_MAX_MRU;
	ppp->out_byte_cnt = 0;

#if defined(NETWORK_IPV4_SUPPORTED)
	ppp->ipcp_id = (uint8_t)NETWORK_RANDOM();
	ppp->ipcp_state = 0;
	ppp->our_ipv4 = 0;
	ppp->peer_ipv4 = 0;
	ppp->ipcp_timeout_start = 0;
	ppp->ipcp_retry_count = 0;

#if defined(NETWORK_DNS_SUPPORT)
	ppp->primary_dns = 0;
	ppp->secondary_dns = 0;
#endif // NETWORK_DNS_SUPPORT

#endif // NETWORK_IPV4_SUPPORTED

#if defined(NETWORK_IPV6_SUPPORTED)
	memset(ppp->peer_interface_id,0,sizeof(ppp->peer_interface_id));

#if defined(PPP_IPV6_INTERFACE_ID)
	memcpy(ppp->our_interface_id, ipv6_interface_id, sizeof(ipv6_interface_id));
#else
	memset(ppp->our_interface_id,0,sizeof(ppp->our_interface_id));
#endif

	ppp->ipv6cp_id = (uint8_t)NETWORK_RANDOM();
	ppp->ipv6cp_state = 0;
	ppp->ipv6cp_timeout_start = 0;
	ppp->ipv6cp_retry_count = 0;
#endif  // defined(NETWORK_IPV6_SUPPORTED)

	ppp->authentication_protocol = 0;
	ppp->authentication_timeout_start = 0;
	ppp->auth_id = (uint8_t)NETWORK_RANDOM();
	ppp->we_are_authenticated = 0;
	ppp->peer_is_authenticated = 0;
	ppp->peer_wants_authentication = 0;
	ppp->auth_retry_count = 0;
#if defined(PPP_ALLOW_SERIAL_TIMEOUT)
	ppp->serial_tx_timed_out = 0;
#endif
}

void ppp_init_state(ppp_state_t *ppp)
{
	memset(ppp, 0, sizeof(ppp_state_t));
	OS_SYS_CREATESEMAPHORE(ppp->TransmitterLock, 1);
	ppp->we_require_authentication = PPP_DEFAULT_CLIENT_AUTHENTICATION;
	// ppp->we_require_authentication = PPP_PROTOCOL_PAP;
	//ppp->we_require_authentication = PPP_PROTOCOL_CHAP;
	ppp->chap_reauthentication_period_ms = PPP_DEFAULT_CHAP_REAUTHENTICATIN_PERIOD;
	ppp_reset_state(ppp);
}

void ppp_lock_transmitter(ppp_state_t *ppp)
{
	OS_SYS_GETSEMAPHORE(ppp->TransmitterLock, OS_SYS_TIMEOUT_FOREVER);
}

void ppp_unlock_transmitter(ppp_state_t *ppp)
{
	OS_SYS_POSTSEMAPHORE(ppp->TransmitterLock);
}
// -----------------------------------------------------------------------------
// FCS calculations based on RFC1662
//
static uint16_t fcstab[256] = {
   0x0000, 0x1189, 0x2312, 0x329b, 0x4624, 0x57ad, 0x6536, 0x74bf,
   0x8c48, 0x9dc1, 0xaf5a, 0xbed3, 0xca6c, 0xdbe5, 0xe97e, 0xf8f7,
   0x1081, 0x0108, 0x3393, 0x221a, 0x56a5, 0x472c, 0x75b7, 0x643e,
   0x9cc9, 0x8d40, 0xbfdb, 0xae52, 0xdaed, 0xcb64, 0xf9ff, 0xe876,
   0x2102, 0x308b, 0x0210, 0x1399, 0x6726, 0x76af, 0x4434, 0x55bd,
   0xad4a, 0xbcc3, 0x8e58, 0x9fd1, 0xeb6e, 0xfae7, 0xc87c, 0xd9f5,
   0x3183, 0x200a, 0x1291, 0x0318, 0x77a7, 0x662e, 0x54b5, 0x453c,
   0xbdcb, 0xac42, 0x9ed9, 0x8f50, 0xfbef, 0xea66, 0xd8fd, 0xc974,
   0x4204, 0x538d, 0x6116, 0x709f, 0x0420, 0x15a9, 0x2732, 0x36bb,
   0xce4c, 0xdfc5, 0xed5e, 0xfcd7, 0x8868, 0x99e1, 0xab7a, 0xbaf3,
   0x5285, 0x430c, 0x7197, 0x601e, 0x14a1, 0x0528, 0x37b3, 0x263a,
   0xdecd, 0xcf44, 0xfddf, 0xec56, 0x98e9, 0x8960, 0xbbfb, 0xaa72,
   0x6306, 0x728f, 0x4014, 0x519d, 0x2522, 0x34ab, 0x0630, 0x17b9,
   0xef4e, 0xfec7, 0xcc5c, 0xddd5, 0xa96a, 0xb8e3, 0x8a78, 0x9bf1,
   0x7387, 0x620e, 0x5095, 0x411c, 0x35a3, 0x242a, 0x16b1, 0x0738,
   0xffcf, 0xee46, 0xdcdd, 0xcd54, 0xb9eb, 0xa862, 0x9af9, 0x8b70,
   0x8408, 0x9581, 0xa71a, 0xb693, 0xc22c, 0xd3a5, 0xe13e, 0xf0b7,
   0x0840, 0x19c9, 0x2b52, 0x3adb, 0x4e64, 0x5fed, 0x6d76, 0x7cff,
   0x9489, 0x8500, 0xb79b, 0xa612, 0xd2ad, 0xc324, 0xf1bf, 0xe036,
   0x18c1, 0x0948, 0x3bd3, 0x2a5a, 0x5ee5, 0x4f6c, 0x7df7, 0x6c7e,
   0xa50a, 0xb483, 0x8618, 0x9791, 0xe32e, 0xf2a7, 0xc03c, 0xd1b5,
   0x2942, 0x38cb, 0x0a50, 0x1bd9, 0x6f66, 0x7eef, 0x4c74, 0x5dfd,
   0xb58b, 0xa402, 0x9699, 0x8710, 0xf3af, 0xe226, 0xd0bd, 0xc134,
   0x39c3, 0x284a, 0x1ad1, 0x0b58, 0x7fe7, 0x6e6e, 0x5cf5, 0x4d7c,
   0xc60c, 0xd785, 0xe51e, 0xf497, 0x8028, 0x91a1, 0xa33a, 0xb2b3,
   0x4a44, 0x5bcd, 0x6956, 0x78df, 0x0c60, 0x1de9, 0x2f72, 0x3efb,
   0xd68d, 0xc704, 0xf59f, 0xe416, 0x90a9, 0x8120, 0xb3bb, 0xa232,
   0x5ac5, 0x4b4c, 0x79d7, 0x685e, 0x1ce1, 0x0d68, 0x3ff3, 0x2e7a,
   0xe70e, 0xf687, 0xc41c, 0xd595, 0xa12a, 0xb0a3, 0x8238, 0x93b1,
   0x6b46, 0x7acf, 0x4854, 0x59dd, 0x2d62, 0x3ceb, 0x0e70, 0x1ff9,
   0xf78f, 0xe606, 0xd49d, 0xc514, 0xb1ab, 0xa022, 0x92b9, 0x8330,
   0x7bc7, 0x6a4e, 0x58d5, 0x495c, 0x3de3, 0x2c6a, 0x1ef1, 0x0f78
};

static uint16_t ppp_fcs_step(uint16_t old_fcs, uint8_t b)
{
	uint16_t fcs;
	fcs = (old_fcs >> 8) ^ fcstab[(old_fcs ^ b) & 0xff];
	return fcs;
}

static uint8_t ppp_get_byte(ppp_state_t *ppp)
{
	uint8_t b;
	set_debug_reg(0, 1);
	b = serial_getchar((Serial_t *)(ppp->dev));
	set_debug_reg(0, 0);

#if (PPP_VERBOSE_INPUT > 1)
	PRINTF("ppp< %02x %c\r\n", b, ((b > 32) && (b < 128)) ? b : '.');
#endif
	return b;
}

#if defined(PPP_ALLOW_SERIAL_TIMEOUT)
static void ppp_put_byte(ppp_state_t *ppp, uint8_t b)
{
	//PRINTF("ppp> %02x %c\r\n", b, ((b > 32) && (b < 128)) ? b : '.');
	if (ppp->serial_tx_timed_out) // Packet is already ruined, so don't even try.
	{
		return;
	}

	set_debug_reg(1, 1);
	if (0 != serial_putchar_with_timeout((Serial_t *)(ppp->dev), b, OS_SYS_MS_TO_TICKS(PPP_SERIAL_TIMEOUT_MS)))
	{
		ppp->serial_tx_timed_out = 1;
	}
	set_debug_reg(1, 0);
}
#else
static void ppp_put_byte(ppp_state_t *ppp, uint8_t b)
{
	//PRINTF("ppp> %02x %c\r\n", b, ((b > 32) && (b < 128)) ? b : '.');
	set_debug_reg(1, 1);
	serial_putchar((Serial_t *)(ppp->dev), b);
	set_debug_reg(1, 0);
}
#endif

#if defined(INTERNAL_PACKET_TEST)
static uint8_t tmp_buff[1024];
static int tmp_buff_ix = 0;
#endif

void ppp_output_byte(ppp_state_t *ppp, uint8_t b)
{
#if defined(INTERNAL_PACKET_TEST)
	tmp_buff[tmp_buff_ix++] = b;
#endif
#if (PPP_VERBOSE_OUTPUT > 1)
	PRINTF("%s b = 0x%02x\r\n", __FUNCTION__, b);
#endif
	ppp->out_byte_cnt++;
	ppp->tx_fcs = ppp_fcs_step(ppp->tx_fcs, b);
	if ((PPP_FLAG_BYTE == b) || (PPP_CONTROL_ESCAPE_BYTE == b) || (((b < 0x20) && (((uint32_t)1) << b) & ppp->peer_accm)))
	{
		ppp_put_byte(ppp, PPP_CONTROL_ESCAPE_BYTE);
		b ^= PPP_ESCAPE_MASK;
	}
	ppp_put_byte(ppp, b);
}

void ppp_output_word(ppp_state_t *ppp, uint16_t w)
{
	ppp_output_byte(ppp, (uint8_t)(0xff & (w >> 8)));
	ppp_output_byte(ppp, (uint8_t)(0xff & w));
}

void ppp_output_dword(ppp_state_t *ppp, uint32_t dw)
{
	ppp_output_word(ppp, (uint16_t)(0xffff & (dw >> 16)));
	ppp_output_word(ppp, (uint16_t)(0xffff & dw));
}

void ppp_output_bytes(ppp_state_t *ppp, const uint8_t *buffer, unsigned int length)
{
	unsigned int i;
	for (i = 0; i < length; i++)
	{
		ppp_output_byte(ppp, buffer[i]);
	}
}

void ppp_output_frame_start(ppp_state_t *ppp, uint16_t protocol)
{
#if defined(INTERNAL_PACKET_TEST)
	tmp_buff_ix = 1;
	tmp_buff[0] = PPP_FLAG_BYTE;
#endif
#if defined(PPP_ALLOW_SERIAL_TIMEOUT)
	ppp->serial_tx_timed_out = 0;
#endif
	ppp->tx_fcs = PPPINITFCS16;
	ppp_put_byte(ppp,  PPP_FLAG_BYTE);
	ppp->out_byte_cnt = 1;
	ppp_output_byte(ppp, PPP_ADDRESS_BYTE);
	ppp_output_byte(ppp, PPP_CONTROL_UI);
#if 0
	if (0x100 > protocol)
	{
		// This may require negotiating some compression option.
		ppp_output_byte(ppp, (uint8_t)protocol);
	}
	else
	{
		ppp_output_word(ppp, protocol);
	}
#else
	ppp_output_word(ppp, protocol);
#endif
}

void ppp_output_ncp_packet_header(ppp_state_t *ppp, uint8_t code, uint8_t identifier, uint16_t length)
{
	ppp_output_byte(ppp, code);
	ppp_output_byte(ppp, identifier);
	ppp_output_word(ppp, length);
}

void ppp_output_frame_end(ppp_state_t *ppp)
{
	uint16_t fcs = 0xFFFF ^ ppp->tx_fcs;
	ppp_output_byte(ppp, (uint8_t)(0xFF & fcs));
	ppp_output_byte(ppp, (uint8_t)(0xFF & (fcs >> 8)));
	ppp_put_byte(ppp,  PPP_FLAG_BYTE);
	ppp->out_byte_cnt++;
#if defined(PPP_ALLOW_SERIAL_TIMEOUT)
	if (0 == ppp->serial_tx_timed_out)
	{
		NetStats.ppp_tx++;
	}
#else
	NetStats.ppp_tx++;
#endif
}

int ppp_output_internet_packet(ppp_state_t *ppp, uint16_t protocol, uint8_t *buffer, unsigned int length)
{
	int f;
#if defined(NETWORK_VERBOSE_PPP_IPV4) || defined(NETWORK_VERBOSE_PPP_IPV6)
	if (0 != (network_verbose & (NETWORK_VERBOSE_PPP_IPV4|NETWORK_VERBOSE_PPP_IPV6)))
	{
		PRINTF("%s(ppp, 0x%04x, %p, %u)\r\n", __FUNCTION__, protocol, buffer, length);
		HEXDUMP(buffer, length);
	}
#endif

	f = ((PPP_PROTOCOL_IP == protocol) && ppp->net->net_is_ready);

#if defined(NETWORK_IPV6_SUPPORTED)
	f = f || ((PPP_PROTOCOL_IPV6 == protocol) && ppp->net->net_is_ipv6_initialized);
#endif

	if (f)
	{
		ppp_lock_transmitter(ppp);
			ppp_output_frame_start(ppp, protocol);
			ppp_output_bytes(ppp, buffer, length);
			ppp_output_frame_end(ppp);
		ppp_unlock_transmitter(ppp);
#if defined(PPP_ALLOW_SERIAL_TIMEOUT)
		if (ppp->serial_tx_timed_out)
		{
			// If we have timed out waiting for a byte to be transmitted, return the same error
			// as the Ethernet interface would if it could not get a transmit buffer.
			return ETHERNET_RESULT_NO_BUFFER;
		}
#endif
		return 0;

	}
	return -1;
}

void ncp_send_config_response(ppp_state_t *ppp, uint16_t protocol, uint8_t *options, uint16_t options_length, uint8_t identifier, uint8_t response, uint8_t *rec)
{
	uint8_t *p = options;
	uint8_t option_length;
	uint16_t cnt = 0;
	uint16_t options_size = 0;

	while(p < (options + options_length))
	{
		option_length = p[1];

		if (response == rec[cnt])
		{
			options_size += option_length;
		}

		p += option_length;
		cnt++;
	}

	ppp_output_frame_start(ppp, protocol);
	ppp_output_ncp_packet_header(ppp, response, identifier, options_size + 4);

	p = options;
	cnt = 0;

	while(p < (options + options_length))
	{
		option_length = p[1];

		if (response == rec[cnt])
		{
			//PRINTF("OPTION = %d\r\n", p[0]);
			ppp_output_bytes(ppp, p, option_length);
		}

		cnt++;
		p += option_length;
	}

	ppp_output_frame_end(ppp);
}

void ppp_ncp_send_terminate_ack(ppp_state_t *ppp, uint16_t protocol, uint8_t identifier)
{
	ppp_output_frame_start(ppp, protocol);
	ppp_output_ncp_packet_header(ppp, PPP_CODE_TERMINATE_ACK, identifier, 4);
	ppp_output_frame_end(ppp);
}

// PPP HDLC-like frame structure (from https://www.rfc-editor.org/rfc/rfc1662)
//
// +----------+----------+----------+
// |   Flag   | Address  | Control  |
// | 01111110 | 11111111 | 00000011 |
// +----------+----------+----------+
// +----------+-------------+---------+
// | Protocol | Information | Padding |
// | 8/16 bits|      *      |    *    |
// +----------+-------------+---------+
// +----------+----------+-----------------
// |   FCS    |   Flag   | Inter-frame Fill
// |16/32 bits| 01111110 | or next Address
// +----------+----------+-----------------
//
#if defined(INTERNAL_PACKET_TEST)
uint8_t test_packet[] = {
		0x7E, 0xFF, 0x03, 0xC0, 0x21, 0x01, 0x01, 0x00,
		0x14, 0x02, 0x06, 0x00, 0x00, 0x00, 0x00, 0x05,
		0x06, 0xC2, 0xED, 0xDA, 0x41, 0x07, 0x02, 0x08,
		0x02, 0x2F, 0x1E
};

int already_tested = 0;

int ppp_receive_serial_packet(ppp_state_t *ppp)
{
	uint8_t *p;
	uint8_t b;
	int i;
	uint16_t fcs = PPPINITFCS16;
	uint16_t len;

	switch(already_tested)
	{
		case 0:
			len = sizeof(test_packet);
			p = test_packet;
			break;
		case 1:
			len = tmp_buff_ix;
			p = tmp_buff;
			break;
		default:
			while(1);
			return -1;
	}
	already_tested++;

	ppp->rx_packet_buffer[0] = p[0];

	for (i = 1; i < len; i++)
	{
		b = p[i];
		ppp->rx_packet_buffer[i] = b;
		fcs = ppp_fcs_step(fcs, b);
	}
	ppp->rx_packet_length = len;
	ppp->rx_fcs = fcs;

	HEXDUMP(ppp->rx_packet_buffer, ppp->rx_packet_length);
	return 0;
}
#else
int ppp_receive_serial_packet(ppp_state_t *ppp)
{
	uint8_t b;
	uint16_t fcs = PPPINITFCS16;
	uint16_t len;

#if (PPP_VERBOSE_INPUT > 0)
	PRINTF("%s(ppp)\r\n", __FUNCTION__);
#endif

	b = ppp_get_byte(ppp);
	if (PPP_FLAG_BYTE == b)
	{
		ppp->rx_packet_buffer[0] = b;
		len = 1;
	}
	else
	{
		if (PPP_CONTROL_ESCAPE_BYTE == b)
		{
			b = ppp_get_byte(ppp);
			b ^= PPP_ESCAPE_MASK;
		}
		ppp->rx_packet_buffer[0] = PPP_FLAG_BYTE;
		ppp->rx_packet_buffer[1] = b;
		fcs = ppp_fcs_step(fcs, b);
		len = 2;
	}

	b = ppp_get_byte(ppp);

	while ((len < (PPP_RX_PACKET_BUFFER_SIZE)) && (PPP_FLAG_BYTE != b))
	{
		if (PPP_CONTROL_ESCAPE_BYTE == b)
		{
			b = ppp_get_byte(ppp);
			b ^= PPP_ESCAPE_MASK;
		}
		ppp->rx_packet_buffer[len++] = b;
		fcs = ppp_fcs_step(fcs, b);
		b = ppp_get_byte(ppp);
	}

	ppp->rx_packet_length = len;
	ppp->rx_fcs = fcs;

	if ((len >= (PPP_RX_PACKET_BUFFER_SIZE)) && (PPP_FLAG_BYTE != b))
	{
		return -1;
	}

	return 0;
}
#endif

void ppp_process_packet(ppp_state_t *ppp)
{
	bool f;
	uint8_t *buff = ppp->rx_packet_buffer;
	uint16_t len = ppp->rx_packet_length;
	uint16_t protocol;

	if (PPPGOODFCS16 != ppp->rx_fcs)
	{
#if defined(NETWORK_VERBOSE_PPP_ERROR)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_ERROR))
		{
			PUTS("FCS Error!\r\n");
			HEXDUMP(buff, len);
		}
#endif
		return;
	}

	f = (PPP_FLAG_BYTE == buff[0]) && (PPP_ADDRESS_BYTE == buff[1]) && (PPP_CONTROL_UI == buff[2]);

	if (!f)
	{
#if defined(NETWORK_VERBOSE_PPP_ERROR)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP_ERROR))
		{
			PUTS("Packet is ill-formed.\r\n");
			HEXDUMP(buff, 4);
		}
#endif
		return;
	}

	NetStats.ppp_rx++;	// Here we only count well-formed packets, not just any stream of bytes coming out of a serial port.

	protocol = (256 * buff[3]) + buff[4];
#if defined(NETWORK_VERBOSE_PPP)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
	{
		PRINTF("PPP Protocol = 0x%04x\r\n", protocol);
	}
#endif

	switch (protocol)
	{
	case PPP_PROTOCOL_PADDING:
#if defined(NETWORK_VERBOSE_PPP)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
		{
			PUTS("PPP PROTOCOL PADDING\r\n");
		}
#endif
		break;

	case PPP_PROTOCOL_LCP:
#if defined(NETWORK_VERBOSE_PPP)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
		{
			PUTS("PPP PROTOCOL LCP\r\n");
		}
#endif
		ppp_process_lcp_packet(ppp, buff + 5);
		break;

	case PPP_PROTOCOL_IPCP:
#if defined(NETWORK_VERBOSE_PPP)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
		{
			PUTS("PPP PROTOCOL IPCP\r\n");
		}
#endif
#if defined(NETWORK_IPV4_SUPPORTED)
		if ((PPP_PHASE_NETWORK == ppp->phase) || (PPP_PHASE_TERMINATE == ppp->phase))
		{
			ppp_process_ipcp_packet(ppp, buff + 5);
		}
#else
		ppp_lcp_send_protocol_reject(ppp, protocol, buff + 3, len - 5);
#endif
		break;

	case PPP_PROTOCOL_IPV6CP:
#if defined(NETWORK_VERBOSE_PPP)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
		{
			PUTS("PPP PROTOCOL IPV6CP\r\n");
		}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
		ppp_process_ipv6cp_packet(ppp, buff + 5);
#else
		ppp_lcp_send_protocol_reject(ppp, protocol, buff + 3, len - 5);
#endif
		break;

	case PPP_PROTOCOL_PAP:
#if defined(NETWORK_VERBOSE_PPP)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
		{
			PUTS("PPP PROTOCOL PAP\r\n");
			HEXDUMP(buff, len);
		}
#endif
		if ((PPP_PHASE_AUTHENTICATE == ppp->phase) && (PPP_PROTOCOL_PAP == ppp->authentication_protocol))
		{
			ppp_process_pap_packet(ppp, buff + 5);
		}
		// ppp_lcp_send_protocol_reject(ppp, protocol, buff + 3, len - 5);
		break;

	case PPP_PROTOCOL_CHAP:
#if defined(NETWORK_VERBOSE_PPP)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
		{
			PUTS("PPP PROTOCOL CHAP\r\n");
			HEXDUMP(buff, len);
		}
#endif
		if (((PPP_PHASE_AUTHENTICATE == ppp->phase) || (PPP_PHASE_NETWORK == ppp->phase)) && (PPP_PROTOCOL_CHAP == ppp->authentication_protocol))
		{
			ppp_process_chap_packet(ppp, buff + 5);
		}
		//ppp_lcp_send_protocol_reject(ppp, protocol, buff + 3, len - 5);
		break;

	case PPP_PROTOCOL_LQR:
#if defined(NETWORK_VERBOSE_PPP)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
		{
			PUTS("PPP PROTOCOL LQR\r\n");
		}
#endif
		ppp_lcp_send_protocol_reject(ppp, protocol, buff + 3, len - 5);
		break;

	case PPP_PROTOCOL_IP:
#if defined(NETWORK_VERBOSE_PPP) && defined(NETWORK_VERBOSE_IP4)
		if ((NETWORK_VERBOSE_PPP|NETWORK_VERBOSE_IP4) == (network_verbose & (NETWORK_VERBOSE_PPP|NETWORK_VERBOSE_IP4)))
		{
			PUTS("PPP PROTOCOL_IPv4\r\n");
			print_all_low_level_headers(ppp->net, buff + 5);
			// HEXDUMP(buff + 5, len - 5);
		}
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
		if (ppp->net->net_is_ready)
		{
			// Run IP packet processing with the transmitter unlocked because it may need to transmit an IP packet
			// and the transmission routine will try to lock it.
			ppp_unlock_transmitter(ppp);
				ppp_process_incoming_ipv4(ppp, buff + 5, len - 7, ppp->tx_buffer, PPP_TX_BUFFER_SIZE);
			ppp_lock_transmitter(ppp);
		}
#endif
		break;

	case PPP_PROTOCOL_IPV6:
#if defined(NETWORK_VERBOSE_PPP) && defined(NETWORK_VERBOSE_IP6)
		if ((NETWORK_VERBOSE_PPP|NETWORK_VERBOSE_IP6) == (network_verbose & (NETWORK_VERBOSE_PPP|NETWORK_VERBOSE_IP6)))
		{
			PUTS("PPP PROTOCOL_IPv6\r\n");
			print_all_low_level_headers(ppp->net, buff + 5);
			// HEXDUMP(buff + 5, len - 7);
		}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	if (ppp->net->net_is_ipv6_initialized)
	{
		// Run IP packet processing with the transmitter unlocked because it may need to transmit an IP packet
		// and the transmission routine will try to lock it.
		ppp_unlock_transmitter(ppp);
			ppp_process_incoming_ipv6(ppp, buff + 5, len - 7, ppp->tx_buffer, PPP_TX_BUFFER_SIZE);
		ppp_lock_transmitter(ppp);
	}
#endif
		break;

	default:
#if defined(NETWORK_VERBOSE_PPP)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
		{
			PUTS("PPP PROTOCOL ????\r\n");
		}
#endif
		ppp_lcp_send_protocol_reject(ppp, protocol, buff + 3, len - 5);
		break;
	}
}


// PPP Phase Diagram (from https://www.rfc-editor.org/rfc/rfc1661.html):
//
//   +------+        +-----------+           +--------------+
//   |      | UP     |           | OPENED    |              | SUCCESS/NONE
//   | Dead |------->| Establish |---------->| Authenticate |--+
//   |      |        |           |           |              |  |
//   +------+        +-----------+           +--------------+  |
//      ^               |                        |             |
//      |          FAIL |                   FAIL |             |
//      +<--------------+             +----------+             |
//      |                             |                        |
//      |            +-----------+    |           +---------+  |
//      |       DOWN |           |    |   CLOSING |         |  |
//      +------------| Terminate |<---+<----------| Network |<-+
//                   |           |                |         |
//                   +-----------+                +---------+
//
//
void ppp_handle_transition_event(ppp_state_t *ppp, uint8_t transition)
{
#if defined(NETWORK_VERBOSE_PPP)
	static const char *transition_names[] = {
			"DOWN", "UP", "OPENED", "AUTHENTICATE", "CLOSING", "FAIL"
	};
	const char *tname;
#if defined(NETWORK_DNS_SUPPORT)
	ip_address_t ip_addr;
#endif

	switch(transition)
	{
		case PPP_EVENT_IPCP_UP:
			tname = "IPCP_UP";
			break;

		case PPP_EVENT_IPCP_DOWN:
			tname = "IPCP_DOWN";
			break;

		case PPP_EVENT_IPV6CP_UP:
			tname = "IPv6CP_UP";
			break;

		case PPP_EVENT_IPV6CP_DOWN:
			tname = "IPv6CP_DOWN";
			break;

		default:
			tname = (transition <= PPP_TRANSITION_FAIL) ? transition_names[transition - 1] : "???";
			break;
	}

	if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
	{
		PRINTF("%s(ppp, %u (%s)) phase=%u\r\n",__FUNCTION__, transition, tname, ppp->phase);
	}
#endif

	switch(transition)
	{
		case PPP_TRANSITION_DOWN:
			PPPInterfaceDeinitialize(ppp->net);
			ppp_reset_state(ppp);
			ppp->net->net_is_link_up = 0;
			ppp->phase = PPP_PHASE_LINK_DEAD;
			break;

		case PPP_TRANSITION_UP:
			ppp->phase = PPP_PHASE_ESTABLISH;
			break;

		case PPP_TRANSITION_OPENED:
			ppp->phase = PPP_PHASE_NETWORK;
#if defined(NETWORK_IPV4_SUPPORTED)
			ppp->ipcp_state = 0;
#endif
#if defined(NETWORK_IPV6_SUPPORTED)
			ppp->ipv6cp_state = 0;
#endif
			ppp->net->net_mtu = ((ppp->peer_mru <= NETWORK_MAX_MTU)? ppp->peer_mru : NETWORK_MAX_MTU);
			ppp->net->net_is_link_up = 1;
			break;

		case PPP_TRANSITION_AUTH:
			PUTS("PPP is entering the 'Authenticate' phase.\r\n");
			ppp->phase = PPP_PHASE_AUTHENTICATE;
			ppp->auth_retry_count = ppp->max_configure;
			break;

		case PPP_TRANSITION_CLOSING:
			ppp->phase = PPP_PHASE_TERMINATE;
			break;

		case PPP_TRANSITION_FAIL:
			PPPInterfaceDeinitialize(ppp->net);
			ppp_reset_state(ppp);
			ppp->phase = PPP_PHASE_LINK_DEAD;
			break;

		case PPP_EVENT_IPCP_UP:
#if defined(NETWORK_IPV4_SUPPORTED)
			ipv4_init_interface(ppp->net);
			ppp->net->net_my_ip_addr = ppp->our_ipv4;
			ppp->net->net_gateway = ppp->peer_ipv4;
			ppp->net->net_netmask = 0xFFFFFFFF;
			// ppp->net->net_is_link_up = 1;
			ppp->net->net_is_ready = 1;
			ppp->net->net_is_configured = 1;

#if defined(NETWORK_DNS_SUPPORT)
			if ((0 != ppp->primary_dns) && (DUMMY_IP4_ADDRESS != ppp->primary_dns))
			{
				SET_IPv4_Addr(ip_addr, ppp->primary_dns);
				record_dns_server(&ip_addr, -1, ppp->net);
			}

			if ((0 != ppp->secondary_dns) && (DUMMY_IP4_ADDRESS != ppp->secondary_dns) && (ppp->primary_dns != ppp->secondary_dns))
			{
				SET_IPv4_Addr(ip_addr, ppp->secondary_dns);
				record_dns_server(&ip_addr, -1, ppp->net);
			}
#endif // NETWORK_DNS_SUPPORT

#if defined(NETWORK_VERBOSE_PPP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
			{
				PRINTF("IPCP is up (0x%08x)\r\n", ppp->net->net_my_ip_addr);
			}
#endif
#endif // NETWORK_IPV4_SUPPORTED
			break;

		case PPP_EVENT_IPCP_DOWN:
#if defined(NETWORK_IPV4_SUPPORTED)
			ppp->net->net_my_ip_addr = 0;
			ppp->net->net_gateway = 0;
			ppp->net->net_netmask = 0;
			// ppp->net->net_is_link_up = 0;
			ppp->net->net_is_ready = 0;
			ppp->net->net_is_configured = 0;

#if defined(NETWORK_DNS_SUPPORT)
			if ( ((0 != ppp->primary_dns) && (DUMMY_IP4_ADDRESS != ppp->primary_dns)) ||
			     ((0 != ppp->secondary_dns) && (DUMMY_IP4_ADDRESS != ppp->secondary_dns)) )
			{
				dns_remove_dependents(ppp->net, 0);
			}
#endif // NETWORK_DNS_SUPPORT

#if defined(NETWORK_VERBOSE_PPP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
			{
				PUTS("IPCP is down.\r\n");
			}
#endif
#endif // NETWORK_IPV4_SUPPORTED
			break;

		case PPP_EVENT_IPV6CP_UP:
#if defined(NETWORK_IPV6_SUPPORTED)
			ipv6_init_interface(ppp->net);
#if defined(NETWORK_VERBOSE_PPP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
			{
				PUTS("IPv6CP is up.\r\n");
			}
#endif
#endif
			break;

		case PPP_EVENT_IPV6CP_DOWN:
#if defined(NETWORK_IPV6_SUPPORTED)
			ppp->net->net_is_ipv6_initialized = 0;
#if defined(NETWORK_VERBOSE_PPP)
			if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
			{
				PUTS("IPv6CP is down.\r\n");
			}
#endif
#endif

		default:
			break;
	}

#if defined(NETWORK_VERBOSE_PPP)
	if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
	{
		PRINTF("Phase (after) = %u\r\n", ppp->phase);
	}
#endif
}

void ppp_periodic(ppp_state_t *ppp)
{
	if ((0 == ppp) || (0 == ppp->dev) || (0 == ppp->net) || (ppp != ppp->net->device))
	{
		// Wrong pointer or the PPP structure hasn't been initialized yet.
		return;
	}
	// Will need to check timeouts here.

	if (PPP_PHASE_LINK_DEAD != ppp->phase)
	{
		ppp_lock_transmitter(ppp);
			ppp_lcp_periodic(ppp);
		ppp_unlock_transmitter(ppp);
	}

#if defined(NETWORK_IPV4_SUPPORTED)
	if ((PPP_PHASE_NETWORK == ppp->phase) || (PPP_PHASE_TERMINATE == ppp->phase))
	{
		ppp_lock_transmitter(ppp);
			ppp_ipcp_periodic(ppp);
		ppp_unlock_transmitter(ppp);
	}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	if ((PPP_PHASE_NETWORK == ppp->phase) || (PPP_PHASE_TERMINATE == ppp->phase))
	{
		ppp_lock_transmitter(ppp);
			ppp_ipv6cp_periodic(ppp);
		ppp_unlock_transmitter(ppp);
	}

	if (ppp->net->net_is_ipv6_initialized)
	{
			ppp_ipv6_periodic(ppp);
	}
#endif

	if ((PPP_PHASE_AUTHENTICATE == ppp->phase) && (PPP_PROTOCOL_PAP == ppp->authentication_protocol))
	{
		ppp_pap_periodic(ppp);
	}
	else if (((PPP_PHASE_AUTHENTICATE == ppp->phase) || (PPP_PHASE_NETWORK == ppp->phase)) && (PPP_PROTOCOL_CHAP == ppp->authentication_protocol))
	{
		ppp_chap_periodic(ppp);
	}
}

int ppp_init(ppp_state_t *ppp, void *dev, network_interface_t *net)
{
	network_verbose |= NETWORK_VERBOSE_PPP_ERROR;
	//network_verbose |= /* NETWORK_VERBOSE_PPP | */ NETWORK_VERBOSE_PPP_LCP;
	network_verbose |= NETWORK_VERBOSE_PPP_AUTH;
	// network_verbose |= NETWORK_VERBOSE_PPP_IPV4;
	ppp_init_state(ppp);
	PPPInterfaceInit(net);
	ppp->dev = dev;
	ppp->net = net;
	net->device = ppp;
	return 0;

}

void ppp_loop(void *p)
{
	ppp_state_t *ppp  = (ppp_state_t *)p;
	int res;

	OS_SYS_ASSERT(0 != ppp);

	while(1)
	{
		res = ppp_receive_serial_packet(ppp);
#if defined(NETWORK_VERBOSE_PPP)
		if (0 != (network_verbose & NETWORK_VERBOSE_PPP))
		{
			PRINTF("%s res=%d FCS=0x%04x\r\n", __FUNCTION__, res, ppp->rx_fcs);
			//HEXDUMP(ppp->rx_packet_buffer, ppp->rx_packet_length);
		}
#endif
		if (0 == res)
		{
			ppp_lock_transmitter(ppp);

				ppp->receiver_idle_timeout_start = OS_SYS_GET_TIME_TICKS();
				ppp->idle_timeout_ms = PPP_DEFAULT_IDLE_TIMEOUT_MS;

				if (PPP_PHASE_LINK_DEAD == ppp->phase)
				{
					ppp_handle_transition_event(ppp, PPP_TRANSITION_UP);
					ppp_lcp_process_event(ppp, PPP_LCP_EVENT_OPEN);
					ppp_lcp_process_event(ppp, PPP_LCP_EVENT_UP);
				}
				ppp_process_packet(ppp);
			ppp_unlock_transmitter(ppp);
		}
	}
}
#endif /* NETWORK_PPP_SUPPORTED */


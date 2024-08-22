/*
* ppp_ipv4.c
*
*  Created on: Oct 18, 2023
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

#if defined(NETWORK_PPP_SUPPORTED) && defined(NETWORK_IPV4_SUPPORTED)
#include <printing.h>

int ppp_process_ipv4_packet(network_interface_t *net, uint8_t *buffer, int length, uint8_t *output_buffer, int output_buffer_length)
{
	int out_length = 0;
	int payload_length = length;
	uint8_t *payload = buffer;
	network_packet_info_t np;

	np.net    = net;
	np.buffer = buffer;
	np.length = length;

	np.type = ETHERTYPE_IP;

	np.payload_offset = net->net_hw_header_size;
	np.protocol = 0xFF;
	SET_IPv4_Addr(np.peer_ip, DUMMY_IP4_ADDRESS);
	SET_IPv4_Addr(np.our_ip, DUMMY_IP4_ADDRESS);
	np.peer_port = 0;
	np.our_port = 0;
	np.is_ipv6 = 0;
	np.is_unicast = 1;

	out_length = process_ipv4(&np, (ip4_header_t *)payload, payload_length,
			                 output_buffer + net->net_hw_header_size,
							 output_buffer_length - net->net_hw_header_size);

	if (0 < out_length)
	{

#if defined(NETWORK_VERBOSE_PPP) && defined(NETWORK_VERBOSE_IP4)
		if ((NETWORK_VERBOSE_PPP|NETWORK_VERBOSE_IP4) == (network_verbose & (NETWORK_VERBOSE_PPP|NETWORK_VERBOSE_IP4)))
		{
			PRINTF("Sending response %d bytes:\r\n", out_length);
			HEXDUMP(output_buffer, out_length);
		}
#endif
	}
	return out_length;
}

void ppp_process_incoming_ipv4(ppp_state_t *ppp, uint8_t *packet, uint16_t packet_length, uint8_t *output_buffer, int output_buffer_length)
{
	int res;
#if defined(NETWORK_VERBOSE_PPP) && defined(NETWORK_VERBOSE_IP4)
	if ((NETWORK_VERBOSE_PPP|NETWORK_VERBOSE_IP4) == (network_verbose & (NETWORK_VERBOSE_PPP|NETWORK_VERBOSE_IP4)))
	{
		PRINTF("%s(ppp, %p, %u)\r\n", __FUNCTION__, packet, packet_length);
	}
#endif

	res = ppp_process_ipv4_packet(ppp->net, packet, packet_length, output_buffer, output_buffer_length);

	if (0 < res)
	{
		(void)ppp_output_internet_packet(ppp, PPP_PROTOCOL_IP, output_buffer, (unsigned int) res);
	}
}
#endif /* NETWORK_PPP_SUPPORTED */



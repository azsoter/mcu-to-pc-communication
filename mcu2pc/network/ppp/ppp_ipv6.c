/*
* ppp_ipv6.c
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
#include <ppp_interface.h>

#if defined(NETWORK_PPP_SUPPORTED) && defined(NETWORK_IPV6_SUPPORTED)
#include <string.h>
#include <printing.h>

int ppp_process_ipv6_packet(network_interface_t *net, uint8_t *buffer, int length, uint8_t *output_buffer, int output_buffer_length)
{
	int out_length = 0;
	int payload_length = length - net->net_hw_header_size;
	uint8_t *payload = buffer + net->net_hw_header_size;
	network_packet_info_t np = { 0 };

	np.net    = net;
	np.buffer = buffer;
	np.length = length;
	np.type = ETHERTYPE_IPV6;
	np.payload_offset = net->net_hw_header_size;
	np.protocol = 0xFF;
	np.peer_port = 0;
	np.our_port = 0;
	np.is_ipv6 = 1;
	np.is_unicast = 1;

	out_length = process_ipv6(&np, (ip6_header_t *)payload, payload_length,
								                 output_buffer + net->net_hw_header_size,
												 output_buffer_length - net->net_hw_header_size);

#if defined(NETWORK_VERBOSE_PPP) && defined(NETWORK_VERBOSE_IP6)
	if (0 < out_length)
	{
		if ((NETWORK_VERBOSE_PPP|NETWORK_VERBOSE_IP6) == (network_verbose & (NETWORK_VERBOSE_PPP|NETWORK_VERBOSE_IP6)))
		{
			PRINTF("Sending response %d bytes:\r\n", out_length);
			HEXDUMP(output_buffer, out_length);
		}
	}
#endif // defined(NETWORK_VERBOSE_PPP) && defined(NETWORK_VERBOSE_IP6)

	return out_length;
}

void ppp_process_incoming_ipv6(ppp_state_t *ppp, uint8_t *packet, uint16_t packet_length, uint8_t *output_buffer, int output_buffer_length)
{
	int res;
#if defined(NETWORK_VERBOSE_PPP) && defined(NETWORK_VERBOSE_IP6)
	if ((NETWORK_VERBOSE_PPP|NETWORK_VERBOSE_IP6) == (network_verbose & (NETWORK_VERBOSE_PPP|NETWORK_VERBOSE_IP6)))
	{
		PRINTF("%s(ppp, %p, %u)\r\n", __FUNCTION__, packet, packet_length);
	}
#endif

	res = ppp_process_ipv6_packet(ppp->net, packet, packet_length, output_buffer, output_buffer_length);

	if (0 < res)
	{
		(void)ppp_output_internet_packet(ppp, PPP_PROTOCOL_IPV6, output_buffer, (unsigned int) res);
	}
}

void ppp_ipv6_periodic(ppp_state_t *ppp)
{
	ipv6_periodic(ppp->net);
}

#endif

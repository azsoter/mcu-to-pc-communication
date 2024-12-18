/*
* ethernet_common.c
*
*  Created on: Feb 5, 2021
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2021-2024.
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

#include <network.h>
#if defined(NETWORK_ETHERNET_SUPPORTED)
#include <ethernet.h>
#include <os_sys.h>
#include <managed_buffers.h>
#include <printing.h>

#if defined(NETWORK_VERBOSE)
void print_ethernet_header(void *header)
{
	ethernet_header_t *eh = (ethernet_header_t *)header;
	print_mac_address(eh->source_mac, "Source");
	print_mac_address(eh->destination_mac, "Destination");
	PRINTF("MAC Type = 0x%04x\r\n", ntohs(eh->ethertype));
}
#endif

int create_ethernet_header(const network_interface_t *net, void *header, uint16_t ether_type, const ethernet_mac_address_t *peer_mac, int is_broadcast)
{	int i;
	ethernet_header_t *eh = (ethernet_header_t *)header;

	OS_SYS_ASSERT(0 != net);
	OS_SYS_ASSERT(sizeof(ethernet_header_t) == net->net_hw_header_size); // Sanity check.

	eh->ethertype = htons(ether_type);

	for (i = 0; i < 6; i++)
	{
		eh->destination_mac[i] = is_broadcast ? 0xFF : peer_mac->bytes[i];
		eh->source_mac[i] = net->net_my_hw_addr.bytes[i];
	}

	return sizeof(ethernet_header_t);
}

#if defined(CONFIG_ETHERNET_TRANSMITTER_THREAD)
OS_SYS_Queue ethernet_xmit_queue;
DATA_ALIGN4(void *ethernet_xmit_queue_buffers[ETHERNET_XMIT_QUEUE_LENGTH]);

int ethernet_enqueue_user_xmit_buffer(const network_interface_t *net, buffer_header_t *mb, uint32_t timeout_ms)
{
	return EnqueueBuffer(&ethernet_xmit_queue, mb, OS_SYS_MS_TO_TICKS(timeout_ms));
}

void ethernet_transmitter_thread(void *p)
{
	buffer_header_t *mb;
	int res;
	OS_SYS_CREATE_QUEUE(ethernet_xmit_queue, ethernet_xmit_queue_buffers, ETHERNET_XMIT_QUEUE_LENGTH);

	while (1)
	{
		//OS_SYS_DELAY(20);
		mb = DequeueBuffer(&ethernet_xmit_queue, OS_SYS_TIMEOUT_FOREVER);
		if (0 != mb) // This really should be always true.
		{
			res = ethernet_transmit_buffer((network_interface_t *)p, mb, ETHERNET_BUFFER_FULL_TIMEOUT_MS);
			if (0 > res)
			{
				PRINTF("%s() res = %d\r\n", res);
			}
		}
	}
}
#endif
// ------------------------------------ Higher level / device independent Ethernet functions -----------------------------------------

int ethernet_process_packet(network_interface_t *net, uint8_t *buffer, int length, uint8_t *output_buffer, int output_buffer_length)
{
	network_packet_info_t np = { 0 };
	int out_length = 0;
	int is_our_mac = 1;
	int looped = 1;
	int i;

	ethernet_header_t *eh = (ethernet_header_t *)buffer;
	ethernet_header_t *oh = (ethernet_header_t *)output_buffer;
	int payload_length = length - sizeof(ethernet_header_t);
	uint8_t *payload = buffer + sizeof(ethernet_header_t);
	uint8_t broadcast_mac_check = 0xFF;

	np.net    = net;
	np.buffer = buffer;
	np.length = length;
	np.type = ntohs(eh->ethertype);
	np.is_unicast = (0 == (0x01 & eh->destination_mac[0])) ? 1 : 0;

	for (i = 0; i < ETHERNET_MAC_ADDRESS_LENGTH; i++)
	{
		np.peer_mac.bytes[i] = eh->source_mac[i];
		np.our_mac.bytes[i]  = eh->destination_mac[i];
		is_our_mac &= (eh->destination_mac[i] == net->net_my_hw_addr.bytes[i]);
		broadcast_mac_check &= eh->destination_mac[i];
		looped &= (eh->source_mac[i] == net->net_my_hw_addr.bytes[i]);
	}

	if (np.is_unicast)
	{
		if (!is_our_mac)
		{
#if defined(NETWORK_VERBOSE_ERROR)
			if (0 != (network_verbose & NETWORK_VERBOSE_ERROR))
			{
				print_mac_address(eh->destination_mac, "Destination MAC address is not ours.");
			}
#endif
			return -1;
		}
	}
	else
	{
		if ((0xFF != broadcast_mac_check)
#if defined(NETWORK_IPV6_SUPPORTED)
				&& !ipv6_check_multicast_mac(net, &(np.our_mac))
#endif
#if defined(NETWORK_IPV4_SUPPORTED)
				&& !ipv4_check_multicast_mac(net, &(np.our_mac))
#endif
		   )
		{
			return -1;
		}
	}

	np.payload_offset = net->net_hw_header_size;
	np.protocol = 0xFF;
	SET_IPv4_Addr(np.peer_ip, DUMMY_IP4_ADDRESS);
	SET_IPv4_Addr(np.our_ip, DUMMY_IP4_ADDRESS);
	np.is_looped = looped;

#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_ETHERNET))
		{
			PRINTF("Ethertype = %#06X\r\n", np.type);
		}
#endif
	switch(np.type)
	{
#if defined(NETWORK_IPV4_SUPPORTED)
		case ETHERTYPE_IP: // IP4 packet.
			out_length = process_ipv4(&np, (ip4_header_t *)payload, payload_length,
					                 output_buffer + net->net_hw_header_size,
									 output_buffer_length - net->net_hw_header_size);
		break;
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
		case ETHERTYPE_IPV6:
			out_length = process_ipv6(&np, (ip6_header_t *)payload, payload_length,
								                 output_buffer + net->net_hw_header_size,
												 output_buffer_length - net->net_hw_header_size);
			break;
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
		case ETHERTYPE_ARP: // APR packet.
			out_length = process_arp(&np, (etharp_header_t *)payload, payload_length,
									output_buffer + net->net_hw_header_size,
									output_buffer_length - net->net_hw_header_size);
		break;
#endif
		default:
			out_length = -1;
		break;
	}

	if (0 < out_length)
	{
		out_length += create_ethernet_header(net, oh, ntohs(eh->ethertype), (ethernet_mac_address_t *)(eh->source_mac), 0);

#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_ETHERNET))
		{
			PRINTF("Sending response %d bytes:\r\n", out_length);
			HEXDUMP(output_buffer, out_length);
		}
#endif
	}
	return out_length;
}

#if defined(CONFIG_ETHERNET_TRANSMITTER_THREAD)
void ethernet_process_incoming(network_interface_t *net, uint8_t *buffer, int length, uint8_t *output_buffer, int output_buffer_length)
{
	buffer_header_t *mb;
	int res, out_length;

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);
	if (0 == mb)
	{
		return;
	}

	out_length = ethernet_process_packet(net, buffer, length, mb->buffer, mb->full_length);

	if (0 >= out_length)
	{
		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
		return;
	}

	mb->data = mb->buffer;
	mb->data_length = out_length;

	res = Ethernet_Transmit_Buffer(net, mb, ETHERNET_BUFFER_FULL_TIMEOUT_MS);


	if (0 > res)
	{
#if defined(NETWORK_VERBOSE_ERROR)
		if (0 != (network_verbose & NETWORK_VERBOSE_ERROR))
		{
			PRINTF("%s(): Failed to transmit response = %d\r\n", __FUNCTION__, res);
		}
#endif
	}
}
#else
void ethernet_process_incoming(network_interface_t *net, uint8_t *buffer, int length, uint8_t *output_buffer, int output_buffer_length)
{
	int res, out_length;

	out_length = ethernet_process_packet(net, buffer, length, output_buffer, output_buffer_length);

	if (0 >= out_length)
	{
		return;
	}

	//res = Ethernet_Transmit_DataPacket(net, output_buffer, out_length, 1);
	res = Ethernet_Transmit_DataPacket(net, output_buffer, out_length, ETHERNET_BUFFER_FULL_TIMEOUT_MS);


	if (0 > res)
	{
#if defined(NETWORK_VERBOSE_ERROR)
		if (0 != (network_verbose & NETWORK_VERBOSE_ERROR))
		{
			PRINTF("%s(): Failed to transmit response = %d\r\n", __FUNCTION__, res);
		}
#endif
	}
}

#endif

#endif // NETWORK_ETHERNET_SUPPORTED

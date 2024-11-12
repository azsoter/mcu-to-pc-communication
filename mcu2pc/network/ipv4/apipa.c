/*
* apipa.c
*
*  Created on: Nov 12, 2024
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2024.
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

// Moving Automatic Private IP Addressing from DHCP to its own file.

#include <network_config.h>

#if defined(NETWORK_ETHERNET_SUPPORTED) && defined(NETWORK_IPV4_SUPPORTED)
#include <stdint.h>
#include <network.h>
#include <ipv4.h>
#include <os_sys.h>
#include <managed_buffers.h>
#include <apipa.h>

int auto_config_check_if_arp_succeded(const network_interface_t *net)
{
	int i, f1, f2;
	f1 = 0;
	f2 = 1;
	for (i = 0; i < ETHERNET_MAC_ADDRESS_LENGTH; i++)
	{
		f1 = f1 || (0 != arp_reply_mac_address.bytes[i]);
		f2 = f2 && (net->net_my_hw_addr.bytes[i] == arp_reply_mac_address.bytes[i]);
	}

	return (f1 &!f2); // Someone has the IP address, and it is not us.
}

// Fall back if DHCP fails or missing.
// https://en.wikipedia.org/wiki/Link-local_address#IPv4
void auto_config_link_local_ipv4(network_interface_t *net)
{
	ip4_address_t candidate_ip = IP4_ADDRESS(169, 254, 1, 1);
	uint32_t dly;
	buffer_header_t *mb;
	int i;

	if (0 == net)
	{
		return;
	}

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return; // Could not grab a buffer.
	}

	while (0 == net->net_is_configured)
	{
		dly = (AUTO_IP_PROBE_MIN + AUTO_IP_PROBE_MAX) / 2;
		dly = OS_SYS_MS_TO_TICKS(dly);
		OS_SYS_MS_SLEEP(AUTO_IP_PROBE_WAIT); // This should be randomized.
		print_ip4_address(candidate_ip, "Autoconf probing for");
		for (i = 0; i < AUTO_IP_PROBE_NUM; i++)
		{
			send_arp_request(net, mb->buffer, candidate_ip, 0);

			OS_SYS_DELAY(dly); // This should be randomized.
			if (auto_config_check_if_arp_succeded(net))
			{
				candidate_ip = (candidate_ip & 0xFFFF0000) | ((candidate_ip & 0xFFFF) + ((OS_SYS_GET_TIME_TICKS()) & 3) + 1);

				if (0xFF == (candidate_ip & 0xFF))
				{
					candidate_ip += 2;
				}

				if (0 == (candidate_ip & 0xFF))
				{
					candidate_ip += 1;
				}

				if (0x0000FF00 == (candidate_ip & 0x0000FF00))
				{
					candidate_ip = IP4_ADDRESS(169, 254, 1, 1); // Just start from the beginning.
				}

				continue;
			}
		}

		ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);

		net->net_my_ip_addr = candidate_ip;
		net->net_netmask = 0xFFFF0000;
		net->net_gateway = 0;
		net->net_is_configured = 1;

		send_arp_request(net, mb->buffer, net->net_my_ip_addr, net->net_my_ip_addr);
		send_arp_request(net, mb->buffer, net->net_my_ip_addr, net->net_my_ip_addr);
		OS_SYS_MS_SLEEP(AUTO_IP_ANNOUNCE_INTERVAL);
		send_arp_request(net, mb->buffer, net->net_my_ip_addr, net->net_my_ip_addr);
	}
	net->net_is_ready = 1;
	print_ip4_address(net->net_my_ip_addr,"Autoconf link local");
}

#endif

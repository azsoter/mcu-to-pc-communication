/*
* dhcp.c
*
*  Created on: Oct 23, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2024.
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

#include <network_config.h>

#if defined(NETWORK_ETHERNET_SUPPORTED) && defined(NETWORK_IPV4_DHCP_SUPPORTED) && defined(NETWORK_IPV4_SUPPORTED)

#include <stdint.h>
#include <string.h>
#include <network.h>
#include <ethernet.h>
#include <ipv4.h>
#include <dhcp.h>
#include <printing.h>
#include <os_sys.h>

#if defined(NETWORK_DNS_SUPPORT)
#include <dns_internal.h>
#include <dns.h>
#endif

uint32_t dhcp_xid = 0x11223344; // This is supposed to be a random number.
uint8_t dhcp_state = DHCP_STATE_INIT_REBOOT;
OS_SYS_Time dhcp_last_state_transition_time = 0;

dhcp_info_t DHCP_Info;

// ------------------------------------------------------
#if defined(NETWORK_VERBOSE_DHCP)
void print_dhcp(dhcp_header_t *dhcp)
{
	uint8_t *p = dhcp->options;
	uint8_t option = 0;
	PRINTF("DHCP: op=0x%02x, htype=0x%02x, hlen=0x%02x, hops=0x%02x\r\n", dhcp->op, dhcp->htype, dhcp->hlen, dhcp->hops);
	PRINTF("DHCP: xid=0x%08x, secs=0x%02x, flags=0x%02x\r\n", ntohl(dhcp->xid), ntohs(dhcp->secs), ntohs(dhcp->flags));
	print_mac_address(dhcp->chaddr, "Chaddr");
	print_ip4_address(ntohl(dhcp->ciaddr), "Client");
	print_ip4_address(ntohl(dhcp->yiaddr), "Your");
	print_ip4_address(ntohl(dhcp->siaddr), "Server");
	print_ip4_address(ntohl(dhcp->giaddr), "Gateway");
	PRINTF("DHCP: Magic Cookie: %02x.%02x.%02x.%02x\r\nDHCP: Options:\r\n", p[0], p[1], p[2], p[3]);
	p += 4;
	while (((p - &(dhcp->options[0])) < 312) && (DHCP_OPTION_END != option))
	{
		option = *p;
		switch(option)
		{
			case DHCP_OPTION_PAD:
				//PUTC('0');
				break;

			case DHCP_OPTION_END:
				PUTS("END\r\n");
				break;

			case DHCP_OPTION_SUBNET_MASK:
				print_ip4_address(IP4_ADDRESS(p[2],p[3],p[4],p[5]), "Net Mask");
				p = p + 1 + p[1];
				break;

			case DHCP_OPTION_REQUESTED_IP_ADDRESS:
				print_ip4_address(IP4_ADDRESS(p[2],p[3],p[4],p[5]), "Requested");
				p = p + 1 + p[1];
				break;

			case DHCP_OPTION_SERVER_IDENTIFIER:
				print_ip4_address(IP4_ADDRESS(p[2],p[3],p[4],p[5]), "Server");
				p = p + 1 + p[1];
				break;

			case DHCP_OPTION_ROUTER:
				print_ip4_address(IP4_ADDRESS(p[2],p[3],p[4],p[5]), "Router");
				p = p + 1 + p[1];
				break;

			case DHCP_OPTION_DHCP_MESSAGE_TYPE:
				PRINTF("DHCP_MESSAGE_TYPE: %d\r\n", p[2]);
				p = p + 1 + p[1];
				break;

			default:
				HEXDUMP(p, p[1] + 2);
				p = p + 1 + p[1];
				break;
		}
		p++;
	}

}
#endif
char *dhcp_state_names[5] = { "INIT-REBOOT", "INIT", "SELECTING", "REQUESTING", "BOUND"};
void print_dhcp_state(void)
{
	PRINTF("dhcp_state = 0x%02x (%s)\r\n", dhcp_state, dhcp_state_names[dhcp_state]);
}

void print_dhcp_info(dhcp_info_t *info)
{
#if defined(NETWORK_DNS_SUPPORT)
	int i;
#endif
	print_ip4_address(info->my_ipaddress, "My");
	print_ip4_address(info->netmask, "Net mask");
	print_ip4_address(info->server_ipaddress, "Server");
	print_ip4_address(info->router_ipaddress, "Router");
#if defined(NETWORK_DNS_SUPPORT)
	for (i = 0; i < DHCP_DNS_SLOTS; i++)
	{
		if (0 != info->dns_address[i])
		{
			print_ip4_address(info->dns_address[i], "DNS");
		}
	}
#endif
	PRINTF("Lease time = %ds\r\n", info->lease_time);
}
// ------------------------------------------------------
void dhcp_set_state(uint8_t state)
{
	dhcp_state = state;
	dhcp_last_state_transition_time = OS_SYS_GET_TIME_TICKS();
}

static void dhcp_store_magic_cookie(dhcp_header_t *dhcph)
{
	// https://tools.ietf.org/html/rfc1541
	dhcph->options[0] = 99;
	dhcph->options[1] = 130;
	dhcph->options[2] = 83;
	dhcph->options[3] = 99;
}

static int dhcp_check_magic_cookie(dhcp_header_t *dhcph)
{
	return ((99 == dhcph->options[0]) && (130 == dhcph->options[1]) && (83 == dhcph->options[2]) && (99 == dhcph->options[3]));
}

int build_dhcp_discover_message(dhcp_header_t *dhcph, const ethernet_mac_address_t *my_mac_addr)
{
	int i;
	uint8_t cnt;
	uint8_t *p;
	OS_SYS_Time t = OS_SYS_GET_TIME_TICKS();
	memset(dhcph, 0, sizeof(dhcp_header_t));
	dhcph->op = DHCP_OP_REQUEST;
	dhcph->htype = DHCP_HTYPE_ETHERNET;
	dhcph->hlen = ETHERNET_MAC_ADDRESS_LENGTH;
	dhcph->hops = 0x00;
	dhcph->flags = htons(0x8000); // Broadcast.
	// dhcp_xid += t;
	dhcph->xid = htonl(dhcp_xid);
	dhcph->secs = htons(((t / 100) + 2));
	for (i = 0; i < ETHERNET_MAC_ADDRESS_LENGTH; i++)
	{
		dhcph->chaddr[i] = my_mac_addr->bytes[i];
	}
	dhcp_store_magic_cookie(dhcph);
	p = &(dhcph->options[4]);

	*p++ = DHCP_OPTION_DHCP_MESSAGE_TYPE;
	*p++ = 1;
	*p++ = DHCP_OPTION_DHCPDISCOVER;

	*p++ = 0;
#if 0
	*p++ = DHCP_OPTION_CLIENT_IDENTIFIER;
	*p++ = 7;
	*p++ = 1; // Ethernet
	for(i = 0; i < 6; i++)
	{
		*p++ = my_mac_address.bytes[i];
	}
#endif

	cnt = 2;
#if defined(NETWORK_DNS_SUPPORT)
	cnt += 1;
#endif
	*p++ = DHCP_OPTION_PARAMETER_REQUEST_LIST;
	*p++ = cnt;
	*p++ = DHCP_OPTION_SUBNET_MASK;
	*p++ = DHCP_OPTION_ROUTER;
#if defined(NETWORK_DNS_SUPPORT)
	*p++ = DHCP_OPTION_DNS;
#endif

	*p++ = DHCP_OPTION_END;
	return (p - (uint8_t *)dhcph);
}

int build_dhcp_request_message(dhcp_header_t *dhcph, dhcp_info_t *info, uint32_t xid, const ethernet_mac_address_t *my_mac_addr)
{
	int i;
	uint8_t *p;
	OS_SYS_Time t = OS_SYS_GET_TIME_TICKS();
	memset(dhcph, 0, sizeof(dhcp_header_t));
	dhcph->op = DHCP_OP_REQUEST;
	dhcph->htype = DHCP_HTYPE_ETHERNET;
	dhcph->hlen = ETHERNET_MAC_ADDRESS_LENGTH;
	dhcph->hops = 0x00;
	dhcph->flags = htons(0x8000); // Broadcast.
	dhcph->xid = htonl(xid);
	dhcph->secs = htons(((t / 100) + 2));
	for (i = 0; i < ETHERNET_MAC_ADDRESS_LENGTH; i++)
	{
		dhcph->chaddr[i] = my_mac_addr->bytes[i];
	}
	//dhcph->ciaddr = htonl(info->my_ipaddress);
	//dhcph->siaddr = htonl(info->server_ipaddress);

	dhcp_store_magic_cookie(dhcph);
	p = &(dhcph->options[4]);

	*p++ = DHCP_OPTION_DHCP_MESSAGE_TYPE;
	*p++ = 1;
	*p++ = DHCP_OPTION_DHCPREQUEST;

	*p++ = 0;
// ----------------------------------------
	*p++ = DHCP_OPTION_REQUESTED_IP_ADDRESS;
	*p++ = 4;
	*p++ = (0xFF & ((info->my_ipaddress) >> 24));
	*p++ = (0xFF & ((info->my_ipaddress) >> 16));
	*p++ = (0xFF & ((info->my_ipaddress) >>  8));
	*p++ = (0xFF & (info->my_ipaddress));
// --------
#if 0
	*p++ = DHCP_OPTION_SERVER_IDENTIFIER;
	*p++ = 4;
	*p++ = (0xFF & ((info->server_ipaddress) >> 24));
	*p++ = (0xFF & ((info->server_ipaddress) >> 16));
	*p++ = (0xFF & ((info->server_ipaddress) >>  8));
	*p++ = (0xFF & (info->server_ipaddress));
#endif
#if 1
	*p++ = DHCP_OPTION_PARAMETER_REQUEST_LIST;
	*p++ = 2;
	*p++ = DHCP_OPTION_SUBNET_MASK;
	*p++ = DHCP_OPTION_ROUTER;
#endif
// ----------------------------------------
	*p++ = DHCP_OPTION_END;
	return (p - (uint8_t *)dhcph);
}

int build_dhcp_decline_message(dhcp_header_t *dhcph, dhcp_info_t *info, uint32_t xid, const ethernet_mac_address_t *my_mac_addr)
{
	int i;
	uint8_t *p;
	OS_SYS_Time t = OS_SYS_GET_TIME_TICKS();
	memset(dhcph, 0, sizeof(dhcp_header_t));
	dhcph->op = DHCP_OP_REQUEST;
	dhcph->htype = DHCP_HTYPE_ETHERNET;
	dhcph->hlen = ETHERNET_MAC_ADDRESS_LENGTH;
	dhcph->hops = 0x00;
	// dhcph->flags = htons(0x8000); // Broadcast.
	dhcph->xid = htonl(xid);
	dhcph->secs = htons(((t / 100) + 2));
	for (i = 0; i < ETHERNET_MAC_ADDRESS_LENGTH; i++)
	{
		dhcph->chaddr[i] = my_mac_addr->bytes[i];
	}
	dhcph->ciaddr = htonl(info->my_ipaddress);
	dhcph->siaddr = htonl(info->server_ipaddress);

	dhcp_store_magic_cookie(dhcph);
	p = &(dhcph->options[4]);

	*p++ = DHCP_OPTION_DHCP_MESSAGE_TYPE;
	*p++ = 1;
	*p++ = DHCP_OPTION_DHCPDECLINE;

	*p++ = 0;
// ----------------------------------------
	*p++ = DHCP_OPTION_REQUESTED_IP_ADDRESS;
	*p++ = 4;
	*p++ = (0xFF & ((info->my_ipaddress) >> 24));
	*p++ = (0xFF & ((info->my_ipaddress) >> 16));
	*p++ = (0xFF & ((info->my_ipaddress) >>  8));
	*p++ = (0xFF & (info->my_ipaddress));
// --------
	*p++ = DHCP_OPTION_SERVER_IDENTIFIER;
	*p++ = 4;
	*p++ = (0xFF & ((info->server_ipaddress) >> 24));
	*p++ = (0xFF & ((info->server_ipaddress) >> 16));
	*p++ = (0xFF & ((info->server_ipaddress) >>  8));
	*p++ = (0xFF & (info->server_ipaddress));
// ----------------------------------------
	*p++ = DHCP_OPTION_END;
	return (p - (uint8_t *)dhcph);
}

#define DHCP_BUFFER_SIZE (NETWORK_SPACE_NEEDED_FOR_HW_HEADERS + NETWORK_SPACE_NEEDED_FOR_IP4_HEADERS + sizeof(udp_header_t) + sizeof(dhcp_header_t))

DATA_ALIGN4(uint8_t dhcp_msg_buffer[DHCP_BUFFER_SIZE]);
int dhcp_msg_buffer_data_length = 0;

int dhcp_add_broadcast_network_headers(network_interface_t *net, uint8_t *buffer)
{
	int i;
	network_packet_info_t npi = { 0 };
	npi.net = net;

	for (i = 0; i < 6; i++)
	{
		npi.our_mac.bytes[i] = net->net_my_hw_addr.bytes[i];
		npi.peer_mac.bytes[i] = 0xFF;
	}

	npi.type = ETHERTYPE_IP;
	SET_IPv4_Addr(npi.our_ip, 0);
	SET_IPv4_Addr(npi.peer_ip, 0xFFFFFFFF);
	npi.protocol = IP_PROTOCOL_UDP;
	npi.peer_port = DHCP_SERVER_PORT;
	npi.our_port  = DHCP_CLIENT_PORT;

	return add_all_headers_for_udp(buffer, &npi, sizeof(dhcp_header_t));
}

int dhcp_send_discover(network_interface_t *net)
{
	int len =  sizeof(dhcp_header_t);
	dhcp_header_t *dhcph = (dhcp_header_t *)(dhcp_msg_buffer + net->net_hw_header_size + net->net_ip4_header_size + net->net_udp_header_size);
	build_dhcp_discover_message(dhcph, &(net->net_my_hw_addr));
	len += dhcp_add_broadcast_network_headers(net, dhcp_msg_buffer);
#if defined(NETWORK_VERBOSE_DHCP)
	if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
	{
		PUTS("\r\ndhcp send discover:\r\n");
		print_all_low_level_headers(net, dhcp_msg_buffer);
		print_dhcp(dhcph);
	}
#endif

	dhcp_msg_buffer_data_length = len;
	return ethernet_transmit_data_packet_with_retries(net, dhcp_msg_buffer, len, ETHERNET_BUFFER_FULL_RETRIES);
}

int dhcp_send_request(network_interface_t *net, dhcp_info_t *info, uint32_t xid)
{
	int len =  sizeof(dhcp_header_t);
	dhcp_header_t *dhcph = (dhcp_header_t *)(dhcp_msg_buffer + net->net_hw_header_size + net->net_ip4_header_size + net->net_udp_header_size);
	build_dhcp_request_message(dhcph, info, xid, &(net->net_my_hw_addr));
	len += dhcp_add_broadcast_network_headers(net, dhcp_msg_buffer);
#if defined(NETWORK_VERBOSE_DHCP)
	if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
	{
		PUTS("\r\ndhcp send request:\r\n");
		print_all_low_level_headers(net, dhcp_msg_buffer);
		print_dhcp(dhcph);
	}
#endif

	//return EthTransmitDataPacket(net, dhcp_msg_buffer, sizeof(dhcp_msg_buffer));
	dhcp_msg_buffer_data_length = len;
	return ethernet_transmit_data_packet_with_retries(net, dhcp_msg_buffer, len, ETHERNET_BUFFER_FULL_RETRIES);
}

int dhcp_send_decline(network_interface_t *net, dhcp_info_t *info, uint32_t xid)
{
	int i;
	int len =  sizeof(dhcp_header_t);
	dhcp_header_t *dhcph = (dhcp_header_t *)(dhcp_msg_buffer + net->net_hw_header_size + net->net_ip4_header_size + net->net_udp_header_size);
	network_packet_info_t npi = { 0 };

	build_dhcp_decline_message(dhcph, info, xid, &(net->net_my_hw_addr));

	npi.net = net;

	for (i = 0; i < ETHERNET_MAC_ADDRESS_LENGTH; i++)
	{
		npi.our_mac.bytes[i] = net->net_my_hw_addr.bytes[i];
		npi.peer_mac.bytes[i] = info->server_mac.bytes[i];
	}

	npi.type = ETHERTYPE_IP;
	SET_IPv4_Addr(npi.our_ip, 0);
	SET_IPv4_Addr(npi.peer_ip, htonl(info->server_ipaddress));
	npi.protocol = IP_PROTOCOL_UDP;
	npi.peer_port = DHCP_SERVER_PORT;
	npi.our_port  = DHCP_CLIENT_PORT;

	len += add_all_headers_for_udp(dhcp_msg_buffer, &npi, sizeof(dhcp_header_t));

#if defined(NETWORK_VERBOSE_DHCP)
	if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
	{
		PUTS("\r\ndhcp send decline:\r\n");
		print_all_low_level_headers(net, dhcp_msg_buffer);
		print_dhcp(dhcph);
	}
#endif

	// return EthTransmitDataPacket(net, dhcp_msg_buffer, sizeof(dhcp_msg_buffer));
	dhcp_msg_buffer_data_length = len;
	return ethernet_transmit_data_packet_with_retries(net, dhcp_msg_buffer, len, ETHERNET_BUFFER_FULL_RETRIES);
}

int dhcp_resend_last(network_interface_t *net)
{
	//return EthTransmitDataPacket(net, dhcp_msg_buffer, sizeof(dhcp_msg_buffer));
	return ethernet_transmit_data_packet_with_retries(net, dhcp_msg_buffer, dhcp_msg_buffer_data_length, ETHERNET_BUFFER_FULL_RETRIES);
}
// ========================================= Incoming Stuff =========================================================================
void dhcp_parse_options(const uint8_t *options, int length, dhcp_info_t *info, uint8_t *message_type)
{
	int i;
	memset(info, 0, sizeof(dhcp_info_t));
	*message_type = 0;
#if defined(NETWORK_DNS_SUPPORT)
	int j, ix;
#endif

	for (i = 4; i < length; i++)
	{
		switch(options[i])
		{
			case DHCP_OPTION_END:
				return;

			case DHCP_OPTION_PAD:
				break;

			case DHCP_OPTION_SUBNET_MASK:
				if (4 == options[i + 1])
				{
					info->netmask = IP4_ADDRESS(options[i + 2], options[i + 3], options[i + 4], options[i + 5]);
				}
				i += options[i + 1] + 1;
				break;

			case DHCP_OPTION_ROUTER:
				if (4 == options[i + 1])
				{
					info->router_ipaddress = IP4_ADDRESS(options[i + 2], options[i + 3], options[i + 4], options[i + 5]);
				}
				i += options[i + 1] + 1;
				break;

#if defined(NETWORK_DNS_SUPPORT)
			case DHCP_OPTION_DNS:
				for (j = 0; (((4 * j) + 3) < options[i + 1]) && (DHCP_DNS_SLOTS > j); j++)
				{
					ix = (4 * j) + i + 2;
					info->dns_address[j] = IP4_ADDRESS(options[ix], options[ix + 1], options[ix + 2], options[ix + 3]);
					// print_ip4_address(info->dns_address[j], "DNS Server");
				}
				i += options[i + 1] + 1;
				break;
#endif

			case DHCP_OPTION_IP_ADDRESS_LEASE_TIME:
				if (4 == options[i + 1])
				{
					info->lease_time = ((0x1000000UL * options[i + 2]) + (0x10000UL * options[i + 3]) + (0x100UL * options[i + 4]) + options[i + 5]);
				}
				i += options[i + 1] + 1;
				break;

			case DHCP_OPTION_SERVER_IDENTIFIER:
				if (4 == options[i + 1])
				{
					info->server_ipaddress = IP4_ADDRESS(options[i + 2], options[i + 3], options[i + 4], options[i + 5]);
				}
				i += options[i + 1] + 1;
				break;

			case DHCP_OPTION_DHCP_MESSAGE_TYPE:
				*message_type = options[i + 2];
				i += options[i + 1] + 1;
				break;

			default:
				i += options[i + 1] + 1;
				break;
		}
	}
}

int process_dhcp_packet(network_packet_info_t *np, dhcp_header_t *dhcph, int length, uint8_t *output, int output_length)
{
	uint8_t message_type;
	dhcp_info_t info = { 0 };
	int options_length;
	int i;

#if defined(NETWORK_VERBOSE_DHCP)
	if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
	{
		PUTS("Incoming DHCP\r\n");
		print_dhcp(dhcph);
	}
#endif

	if (ntohl(dhcph->xid) != dhcp_xid)
	{
#if defined(NETWORK_VERBOSE_DHCP)
		if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
		{
			PUTS("DHCP XID did not match, it is not our negotiation.\r\n");
		}
#endif
		return -1;
	}

	if (DHCP_OP_RESPONSE != dhcph->op)
	{
#if defined(NETWORK_VERBOSE_DHCP)
		if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
		{
			PUTS("Not a DHCP response, ignore it.\r\n");
		}
#endif
		return -1;
	}

	if (!dhcp_check_magic_cookie(dhcph))
	{
#if defined(NETWORK_VERBOSE_DHCP)
		if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
		{
			PUTS("Magic cookie did not match, ignore it.\r\n");
		}
#endif
		return -1;
	}

	for (i = 0; i < ETHERNET_MAC_ADDRESS_LENGTH; i++)
	{
		if (np->net->net_my_hw_addr.bytes[i] != dhcph->chaddr[i])
		{
#if defined(NETWORK_VERBOSE_DHCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
			{
				PUTS("Hardware address didn't match, it is not for us.\r\n");
			}
			return -1;
#endif
		}
	}

	options_length = 312;
	if (length < sizeof(dhcp_header_t))
	{
		options_length -= (sizeof(dhcp_header_t) - length);
	}

	dhcp_parse_options(dhcph->options, options_length, &info, &message_type);

#if defined(NETWORK_VERBOSE_DHCP)
	if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
	{
		PRINTF("Message Type: %d\r\n", message_type);
	}
#endif


	switch(message_type)
	{
		case DHCP_OPTION_DHCPOFFER:
			info.my_ipaddress = ntohl(dhcph->yiaddr);

			//if (0 == info.server_ipaddress)
			//{
			//	info.server_ipaddress = htonl(dhcph->siaddr);
			//}
#if defined(NETWORK_VERBOSE_DHCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
			{
				PUTS("DHCP Offer\r\n");
				print_dhcp_info(&info);
			}
#endif
			DHCP_Info = info;
			send_arp_request(np->net, output, info.my_ipaddress, 0);
			// SendArpRequest(output, info.my_ipaddress, 0);
			dhcp_set_state(DHCP_STATE_SELECTING);

			return 0;

		case DHCP_OPTION_DHCPACK:
			info.my_ipaddress = ntohl(dhcph->yiaddr);

			//if (0 == info.server_ipaddress)
			//{
			//	info.server_ipaddress = htonl(dhcph->siaddr);
			//}
#if defined(NETWORK_VERBOSE_DHCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
			{
				PUTS("DHCP ACK\r\n");
				print_dhcp_info(&info);
			}
#endif
			DHCP_Info = info;
			DHCP_Info.lease_start = OS_SYS_TICKS_TO_SECONDS(OS_SYS_GET_TIME_TICKS());
			// DHCP_Info.lease_time = 300; // For testing.
			dhcp_set_state(DHCP_STATE_BOUND);
			return 0;

		case DHCP_OPTION_DHCPNAK:
#if defined(NETWORK_VERBOSE_DHCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
			{
				PUTS("DHCP NAK\r\n");
			}
#endif
			// We are supposed start from the init state, but the thread that handles DHCP needs to transition there by itself.
			// So here we go to the previous state INIT-REBOOT.
			dhcp_set_state(DHCP_STATE_INIT_REBOOT);
			break;

		default:
			return -1;
	}

	return -1;
}

// ----------------------------------------------------------------------------------------------------------------------------------
static int check_if_arp_succeded(const network_interface_t *net)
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

// Fall back if DHCP fails.
//https://en.wikipedia.org/wiki/Link-local_address#IPv4
void auto_config_link_local_ip(network_interface_t *net)
{
	ip4_address_t candidate_ip = IP4_ADDRESS(169, 254, 1, 1);
	uint32_t dly;
	int i;
	while (0 == net->net_is_configured)
	{
		dly = (AUTO_IP_PROBE_MIN + AUTO_IP_PROBE_MAX) / 2;
		dly = OS_SYS_MS_TO_TICKS(dly);
		OS_SYS_MS_SLEEP(AUTO_IP_PROBE_WAIT); // This should be randomized.
		print_ip4_address(candidate_ip, "Autoconf probing for");
		for (i = 0; i < AUTO_IP_PROBE_NUM; i++)
		{
			send_arp_request(net, dhcp_msg_buffer, candidate_ip, 0);

			OS_SYS_DELAY(dly); // This should be randomized.
			if (check_if_arp_succeded(net))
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

		net->net_my_ip_addr = candidate_ip;
		net->net_netmask = 0xFFFF0000;
		net->net_gateway = 0;
		net->net_is_configured = 1;

		send_arp_request(net, dhcp_msg_buffer, net->net_my_ip_addr, net->net_my_ip_addr);
		send_arp_request(net, dhcp_msg_buffer, net->net_my_ip_addr, net->net_my_ip_addr);
		OS_SYS_MS_SLEEP(AUTO_IP_ANNOUNCE_INTERVAL);
		send_arp_request(net, dhcp_msg_buffer, net->net_my_ip_addr, net->net_my_ip_addr);
	}
	net->net_is_ready = 1;
	print_ip4_address(net->net_my_ip_addr,"Autoconf link local");
}

#define DHCP_RETRANSMIT_TIME_MS 4000

void dhcp_negotiation(network_interface_t *net)
{
	OS_SYS_Time t = OS_SYS_GET_TIME_TICKS();
	//OS_SYS_Time dt;
	OS_SYS_Time timeout = OS_SYS_MS_TO_TICKS(DHCP_NEGOTIATION_TIMEOUT_MS);
	OS_SYS_Time giveup_time = t + timeout;
	uint32_t delta_ms;
	uint32_t retry_time_ms;
#if defined(NETWORK_DNS_SUPPORT)
	ip_address_t dns_ip;
	int i;
	dns_remove_dependents(net, 0);
#endif

	// network_verbose |= NETWORK_VERBOSE_DHCP;

	net->net_is_ready = 0;
	net->net_is_configured = 0;
	net->net_my_ip_addr = 0;
	net->net_netmask = 0;
	net->net_gateway = 0;

	dhcp_state = DHCP_STATE_INIT_REBOOT;
	PUTS("Trying to get IP Address from a DHCP server.....\r\n");

#if defined(NETWORK_VERBOSE_DHCP)
	if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
	{
		print_dhcp_state();
	}
#endif

	retry_time_ms = DHCP_RETRANSMIT_TIME_MS;

	while (OS_SYS_GET_TIME_TICKS() < giveup_time)
	{
		delta_ms = OS_SYS_TICKS_TO_MS(((OS_SYS_GET_TIME_TICKS()) - dhcp_last_state_transition_time));

		//dhcp_send_discover();
		OS_SYS_MS_SLEEP(10);
#if defined(NETWORK_VERBOSE_DHCP)
		if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
		{
			print_dhcp_state();
		}
#endif

		if (DHCP_STATE_BOUND == dhcp_state)
		{
			net->net_netmask = DHCP_Info.netmask;
			net->net_gateway = DHCP_Info.router_ipaddress;
			net->net_my_ip_addr = DHCP_Info.my_ipaddress;
			net->net_is_configured = 1;
			net->net_is_ready = 1;
			for (i = 0; i < (DHCP_DNS_SLOTS); i++)
			{
				SET_IPv4_Addr(dns_ip, DHCP_Info.dns_address[i]);
				record_dns_server(&dns_ip, 0xFFFFFFFF, net);
			}
			break;
		}

		switch(dhcp_state)
		{
		case DHCP_STATE_INIT_REBOOT:
			dhcp_xid += OS_SYS_GET_TIME_TICKS();
			dhcp_set_state(DHCP_STATE_INIT);
			dhcp_send_discover(net);
			retry_time_ms = DHCP_RETRANSMIT_TIME_MS;
			break;

		case DHCP_STATE_INIT:
			if (retry_time_ms < delta_ms)
			{
				dhcp_set_state(DHCP_STATE_INIT);
				dhcp_resend_last(net);
				retry_time_ms = (3 * retry_time_ms) / 2;
			}
			break;

		case DHCP_STATE_SELECTING:
			if (check_if_arp_succeded(net))
			{
#if defined(NETWORK_VERBOSE_DHCP)
				if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
				{
					PUTS("DHCP Someone has the offered IP address.\r\n");
					print_mac_address(arp_reply_mac_address.bytes, "ARP reply");
				}
#endif
				dhcp_send_decline(net, &DHCP_Info, dhcp_xid);
				OS_SYS_MS_SLEEP(2000);
				dhcp_resend_last(net);
				OS_SYS_MS_SLEEP(10000);
				dhcp_set_state(DHCP_STATE_INIT_REBOOT);
			} else if ((OS_SYS_GET_TIME_TICKS() - last_arp_request_time) > OS_SYS_MS_TO_TICKS(1500))
			{
				// Resend the ARP probe from time to time.
				send_arp_request(net, dhcp_msg_buffer, DHCP_Info.my_ipaddress, 0);
				retry_time_ms = DHCP_RETRANSMIT_TIME_MS; // We need to reset this somewhere.
			} else if (retry_time_ms < delta_ms)
			{
				// No ARP reply, assume that the IP address is unused and request to lease it.
				dhcp_set_state(DHCP_STATE_REQUESTING);
				dhcp_send_request(net, &DHCP_Info, dhcp_xid);
				retry_time_ms = DHCP_RETRANSMIT_TIME_MS;
			}
			break;

		case DHCP_STATE_REQUESTING:
			if (retry_time_ms < delta_ms)
			{
				dhcp_set_state(DHCP_STATE_REQUESTING);
				dhcp_resend_last(net);
				retry_time_ms = (3 * retry_time_ms) / 2;
			}
			break;
		}
	}

	if (DHCP_STATE_BOUND == dhcp_state)
	{
		print_ip4_address(net->net_my_ip_addr, "My leased ");
	}
	else
	{
		PUTS("Failed to lease an IP address from DHCP.\r\n");
		auto_config_link_local_ip(net);
	}
}

// After half the IP address lease time has expired just send another request to the server so the lease gets renewed.
// This is just a very crude implementation (request is sent as broadcast) to prevent the lease from expiring
// otherwise we could be using an address that the server has already leased to someone else.
//
// This could be more sophisticated, but for the intended use cases this implementation should do.
//
void dhcp_periodic(network_interface_t *net)
{
	OS_SYS_Time now;
	uint32_t now_s;

	// Only do this if we actually have a leased IP address.
	if (DHCP_STATE_BOUND == dhcp_state)
	{
		now = OS_SYS_GET_TIME_TICKS();
		now_s = OS_SYS_TICKS_TO_SECONDS(now);

		if ( ((DHCP_Info.lease_start + (DHCP_Info.lease_time / 2)) + DHCP_Info.periodic_spacing) < now_s )
		{
#if defined(NETWORK_VERBOSE_DHCP)
			if (0 != (network_verbose & NETWORK_VERBOSE_DHCP))
			{
				PRINTF("start=%8u, period=%8u, spacing=%8u, now_s=%8u\r\n", DHCP_Info.lease_start, DHCP_Info.lease_time, DHCP_Info.periodic_spacing, now_s);
				PUTS("Sending request to renew DHCP IP address lease.\r\n");
			}
#endif
			dhcp_send_request(net, &DHCP_Info, dhcp_xid);
			DHCP_Info.periodic_spacing += 20;
		}
	}
}
#endif // defined(NETWORK_ETHERNET_SUPPORTED) && defined(NETWORK_IPV4_DHCP_SUPPORTED) && defined(NETWORK_IPV4_SUPPORTED)

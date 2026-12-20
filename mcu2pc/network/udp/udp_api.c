/*
* udp_api.c
*
*  Created on: Dec 7, 2020
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2020-2026.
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

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
#include <string.h>
#include <network.h>
#include <net_interface.h>
#include <udp_config.h>
#include <udp_api.h>
#if defined(NETWORK_IPV6_SUPPORTED)
#include <ipv6.h>
#include <ipv6_routing.h>
#endif
#include <network_routing.h>
#include <network_buffers.h>
#include <tl_xmit_buffer.h>
#include <arp_tables.h>
#include <printing.h>

udp_socket_t udp_sockets[MAX_NUMBER_OF_UDP_SOCKETS];
OS_SYS_Semaphore udp_socket_locks[MAX_NUMBER_OF_UDP_SOCKETS];
OS_SYS_Semaphore udp_socket_input_events[MAX_NUMBER_OF_UDP_SOCKETS];

// UDP Global variables.
udp_globals_t UDP_Globals;

void lock_udp(void)
{
	OS_SYS_GETSEMAPHORE(UDP_Globals.udp_lock, OS_SYS_TIMEOUT_FOREVER);
}

void unlock_udp(void)
{
	OS_SYS_POSTSEMAPHORE(UDP_Globals.udp_lock);
}

int udp_index_of_socket(const udp_socket_t *con)
{
	return con - udp_sockets;
}

void udp_lock_socket(udp_socket_t *con)
{
	int index = udp_index_of_socket(con);
	// PRINTF("udp_lock_connection(%u)\r\n", index);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_UDP_SOCKETS > index));
	OS_SYS_GETSEMAPHORE(udp_socket_locks[index], OS_SYS_TIMEOUT_FOREVER);
}

void udp_unlock_socket(udp_socket_t *con)
{
	int index = udp_index_of_socket(con);
	// PRINTF("udp_unlock_connection(%u)\r\n", index);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_UDP_SOCKETS > index));
	OS_SYS_POSTSEMAPHORE(udp_socket_locks[index]);
}

void udp_socket_signal_input(udp_socket_t *con)
{
	int index = udp_index_of_socket(con);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_UDP_SOCKETS > index));
	OS_SYS_POSTSEMAPHORE(udp_socket_input_events[index]);
#if defined(NETWORK_SOCKET_SELECT_SUPPORTED)
	udp_signal_multi_socket_monitoring(con->wait_handle, con, 1);
#endif
}

int udp_socket_wait_input(udp_socket_t *con, OS_SYS_Time time_out)
{
	int index = udp_index_of_socket(con);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_UDP_SOCKETS > index));
	return OS_SYS_GETSEMAPHORE(udp_socket_input_events[index], time_out);
}
// ---------------------------------------------------------------------------
void udp_cleanup_socket_structure(udp_socket_t *con)
{
	memset(con, 0, sizeof(udp_socket_t));
}

void udp_initialize_socket_structure(udp_socket_t *con)
{
	memset(con, 0, sizeof(udp_socket_t));
}
// ---------------------------------------------------------------------------
// Find an unused connection and return it.
// Before returning mark it as used.
udp_socket_t *grab_an_unused_udp_socket(void)
{
	udp_socket_t *con;
	udp_socket_t *ret = 0;
	int i;

    for (i = 0; i < MAX_NUMBER_OF_UDP_SOCKETS; i++)
    {
    	con = &udp_sockets[i];
#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_UDP))
		{
			PRINTF("UDP socket[%u] in_use = %u\r\n", i, con->in_use);
		}
#endif
    	if (!con->in_use)
    	{
    		udp_lock_socket(con);
    		if (!con->in_use)
    		{
    			ret = con;
    			udp_cleanup_socket_structure(ret);
    			udp_initialize_socket_structure(ret);
    			ret->in_use = 1; // This has to be last otherwise it gets wiped out.
    		}
    		udp_unlock_socket(con);

    		if (0 != ret)
    		{
    			return ret;
    		}
    	}
    }
    return 0;
}

// Find the UDP socket open on a certain port.
udp_socket_t *find_udp_socket(uint16_t dest_port)
{
	udp_socket_t *con;
    int i;
    for (i = 0; i < MAX_NUMBER_OF_UDP_SOCKETS; i++)
    {
    	con = &udp_sockets[i];

#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_UDP))
		{
			PRINTF("find_udp_socket(%u): UDP socket[%u] in_use = %u our_port = %u\r\n", dest_port, i, con->in_use, con->our_port);
		}
#endif
    	if (!con->in_use)
    	{
    		continue;
    	}

    	if (con->our_port != dest_port)
    	{
    		continue;
    	}

    	return con;
    }
    return 0;
}

int udp_trasnmit_packet(network_packet_info_t *np, const uint8_t *buff, int len)
{
	int res;
	int headers_length;
	uint8_t *buffer;
	buffer_header_t *mb;

	mb = GetNetworkTransmitBuffer(np->net, OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return -1;
	}

	buffer = mb->data;

	MEMCPY(buffer + np->payload_offset + sizeof(udp_header_t), buff, len);
	headers_length = add_all_headers_for_udp(buffer, np, len);
	// print_all_low_level_headers(np->net, buffer);
	mb->data_length = len + headers_length;
	res = NetInterface_Transmit_Buffer(np, mb, NETWORK_USE_DEFAULT_TIMEOUT);
	return (0 == res) ? (len + headers_length) : -1;
}

int udp_send_packet_to(udp_socket_t *con, const uint8_t *src_buffer, int len, const ip_address_t *ip_address, uint16_t port)
{
	int res;
	network_interface_t *net;
	network_packet_info_t npi = { 0 };


#if !defined(NETWORK_IPV6_SUPPORTED)
	if (!con->is_ipv6)
	{
		return -1;
	}
#endif

#if !defined(NETWORK_IPV4_SUPPORTED)
	if (con->is_ipv6)
	{
		return -1;
	}
#endif

	net = network_get_suitable_interface(&(con->our_ip_address), ip_address, con->is_ipv6);
	OS_SYS_ASSERT(0 != net);

#if defined(NETWORK_IPV4_SUPPORTED)
	if ((!con->is_ipv6) && ((len + net->net_ip4_header_size + sizeof(udp_header_t)) > net->net_mtu))
	{
		return -1;
	}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	if (con->is_ipv6 && ((len + net->net_ip6_header_size + sizeof(udp_header_t)) > net->net_mtu))
	{
		return -1;
	}
#endif

	npi.net = net;
	npi.protocol = IP_PROTOCOL_UDP;
	if (IP_EQ(IP_ADDRESS_ZERO, con->our_ip_address))
	{
		if (!con->is_ipv6)
		{
#if defined(NETWORK_IPV4_SUPPORTED)
			SET_IPv4_Addr(npi.our_ip, net->net_my_ip_addr);
#else
			return -1;
#endif
		}
		else
		{
#if defined(NETWORK_IPV6_SUPPORTED)
			npi.our_ip = *ipv6_choose_our_address(net, ip_address);
#else
			return -1;
#endif

		}
	}
	else
	{
		npi.our_ip = con->our_ip_address;
	}

	npi.our_port = con->our_port;

#if defined(NETWORK_ETHERNET_SUPPORTED)
	npi.our_mac = net->net_my_hw_addr;
#endif

	if (con->is_ipv6)
	{
#if defined(NETWORK_IPV6_SUPPORTED)
		npi.type = ETHERTYPE_IPV6;
		npi.peer_ip = *ip_address;
		npi.payload_offset = net->net_hw_header_size + net->net_ip6_header_size;
#else
		return -1;
#endif
	}
	else
	{
#if defined(NETWORK_IPV4_SUPPORTED)
		npi.type = ETHERTYPE_IP;
		SET_IPv4_Addr(npi.peer_ip, IPv4_Addr(*ip_address));
		npi.payload_offset = net->net_hw_header_size + net->net_ip4_header_size;
#else
		return -1;
#endif
	}
	npi.peer_port = port;

#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		res = fill_in_destination_hardware_address(&npi, ARP_RESPONSE_TIMEOUT_MS);
		if (0 != res)
		{
			return res;
		}
	}
#endif

	res = udp_trasnmit_packet(&npi, src_buffer, len);
	return (0 < res) ? len : -1;
}

int udp_retrieve_input_packet(udp_socket_t *con, uint8_t *dst_buffer, int len, ip_address_t *ip_address, uint16_t *port, int *is_ipv6)
{
	int cnt;

	if (len < 0)
	{
		return NETWORK_ERROR_FAILED;
	}

	if (0 != con->input_is_valid)
	{
		cnt = (len < con->input_length) ? len : con->input_length;
		MEMCPY(dst_buffer, con->input_buffer, cnt);
		*ip_address = con->their_ip_address;
#if defined(NETWORK_IPV6_SUPPORTED)
		*is_ipv6 = con->input_is_ipv6;
#else
		*is_ipv6 = 0;
#endif
		*port = con->their_port;
		con->input_is_valid = 0;
		if (!con->is_connected)
		{
			con->their_ip_address = IP_ADDRESS_ZERO;
			con->their_port = 0;
		}
		// PRINTF("udp_retrieve_input_packet() cnt = %d\r\n", cnt);
		return cnt;
	}

	return NETWORK_ERROR_WOULDBLOCK;
}
// -------------------------------------------------------------------------------------------------------------------------
int process_udp_socket_data(network_packet_info_t *np, const uint8_t *buffer, int length, uint8_t *output, int output_length)
{
	int res = 0;
	int cnt;
	udp_socket_t *udps = find_udp_socket(np->our_port);

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_UDP))
	{
		PUTS("UDP: socket interface\r\n");
	}
#endif

	if (0 == udps)
	{
#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_UDP))
	{
		PRINTF("UDP: Port %u is not open.\r\n", np->our_port);
	}
#endif
		return NETWORK_ERROR_PORT_NOT_OPEN; // This values is specifically checked and an ICMP message is sent back.
	}

	if (length < 0)
	{
		// Negative length is wrong.
		return -1;
	}

	udp_lock_socket(udps);

	// This should never happen, but if it does we should check for MAX size for IPv6 (which works out to be smaller than IPv4)
	// separately. **TODO**
	cnt = (length < UDP_MAX_PACKET_SIZE) ? length : UDP_MAX_PACKET_SIZE;

  	if (udps->is_connected)
    {
    		if ((IP_EQ(udps->their_ip_address, np->peer_ip) && (udps->their_port == np->peer_port)))
    		{
    			MEMCPY(udps->input_buffer, buffer, cnt);
    			udps->input_length = cnt;
    			// IP:port are already filled in for a connected UDP socket, don't touch those.
    			udps->input_is_valid = 1;
#if defined(NETWORK_IPV6_SUPPORTED)
    			udps->input_is_ipv6 = np->is_ipv6;
#endif
    			udp_socket_signal_input(udps);
    			res = 0;
    		}
    		// Socket is connected but the data is not coming from the peer.
    		res = -1;
    }
  	else
  	{
  		// Unconnected UDP socket, just buffer any packet that comes in, and remember where it came from.
		MEMCPY(udps->input_buffer, buffer, cnt);
		udps->input_length = cnt;
		udps->their_ip_address = np->peer_ip;
		udps->their_port = np->peer_port;
#if defined(NETWORK_IPV6_SUPPORTED)
		udps->input_is_ipv6 = np->is_ipv6;
#endif
		udps->input_is_valid = 1;
		udp_socket_signal_input(udps);
		res = 0;
  	}
  	udp_unlock_socket(udps);

  	return res;
}

// Find a connection where our side uses a certain port number.
// Needed for socket_bind().
udp_socket_t *udp_find_port(uint16_t port)
{
	int i;
	udp_socket_t *udps;
	for (i = 0; i < MAX_NUMBER_OF_UDP_SOCKETS; i++)
	{
		udps = &(udp_sockets[i]);
		if ((udps->in_use) && (port == udps->our_port))
		{
			return udps;
		}
	}
	return 0;
}

int udp_is_readable(const udp_socket_t *con)
{
	return con->in_use && con->input_is_valid;
}

int udp_is_writable(const udp_socket_t *con)
{
	 // In theory you can always send a UDP datagram, we have no buffering "behind the scenes",
	 // so any valid socket is always writable.
	return con->in_use;
}

int udp_init(void)
{
	int i;
	// network_verbose |= NETWORK_VERBOSE_UDP;
	// network_verbose |= NETWORK_VERBOSE_IP4 | NETWORK_VERBOSE_ETHERNET;
	OS_SYS_CREATESEMAPHORE(UDP_Globals.udp_lock, 1);

	for (i = 0; i < MAX_NUMBER_OF_UDP_SOCKETS; i++)
	{
		OS_SYS_CREATESEMAPHORE(udp_socket_locks[i], 1);
		OS_SYS_CREATESEMAPHORE(udp_socket_input_events[i], 1);
	}
	return 0;
}

#endif

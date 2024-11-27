/*
* tcp_internals.c
*
*  Created on: Nov 20, 2020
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

#include <tcp_internals.h>
#include <arp_tables.h>
#include <printing.h>

#if defined(NETWORK_IPV6_SUPPORTED)
#include <ipv6_routing.h>
#endif

#include <network_routing.h>

#if defined(NETWORK_TCP_SUPPORTED)
int tcp_user_close(tcp_connection_t *con)
{
	OS_SYS_ASSERT(0 != con);
	tcp_lock_connection(con);
#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_TCP_INTERACTION))
	{
		PRINTF("tcp_user_close() state = %u\r\n", con->state);
	}
#endif
	switch(con->state)
	{
	case TCP_STATE_CLOSED: // Socket is already closed, just clean it up.
		tcp_cleanup_connection_structure(con);
		break;

	case TCP_STATE_LISTEN: // Socket is listening (not connected to a peer), just clean it up.
		tcp_cull_dependents(con);
		tcp_cleanup_connection_structure(con);
		break;

	case TCP_STATE_SYN_SENT:
		/** TODO Check this **/
		// Just clean up and go back to closed.
		tcp_cleanup_connection_structure(con);
		break;

	case TCP_STATE_SYN_RECEIVED:
		/** TODO Check this. **/
		con->user_close = 1;
		break;

	case TCP_STATE_ESTABLISHED:
		con->user_close = 1;
		if (0 == con->output_bytes_in_buffer)
		{
			con->out_flags = TCP_FLAG_ACK | TCP_FLAG_FIN;
			tcp_transmit_data(con);
			tcp_change_state(con, TCP_STATE_FIN_WAIT1);
		}
		con->timeout_timer_ms = 2 * TCP_MSL;
		con->retransmit_timer_ms = con->rto_ms;
		break;

	case TCP_STATE_CLOSE_WAIT:
		con->user_close = 1;
		if (0 == con->output_bytes_in_buffer)
		{
			con->out_flags = TCP_FLAG_ACK | TCP_FLAG_FIN;
			tcp_transmit_data(con);
			tcp_change_state(con, TCP_STATE_LASTACK);
		}
		con->timeout_timer_ms = 2 * TCP_MSL;
		con->retransmit_timer_ms = con->rto_ms;
		break;

	default:
		con->user_close = 1;
		break;
	}
	tcp_unlock_connection(con);
	return 0;
}

#if 0
// This may be necessary for a blocking close.
int tcp_wait_flush_output(tcp_connection_t *con)
{
	OS_SYS_ASSERT(0 != con);

	tcp_lock_connection(con);
	tcp_connection_reset_output(con);
	tcp_unlock_connection(con);

	while (0 != con->output_bytes_in_buffer)
	{
		if ((TCP_STATE_ESTABLISHED != con->state) && (TCP_STATE_CLOSE_WAIT != con->state))
		{
			// We are not even in a state where we should be transmitting.
			return -1;
		}

		tcp_connection_wait_output(con, OS_SYS_TIMEOUT_FOREVER);
	}
	return 0;
}
#endif
int tcp_user_read(tcp_connection_t *con, uint8_t *user_buffer, int length)
{
	int res = -1;
	OS_SYS_ASSERT(0 != con);

	if (0 >= length)
	{
		return 0;
	}

	tcp_lock_connection(con);
		res = tcp_read_incoming_data(con, user_buffer, length);
	tcp_unlock_connection(con);

	return res;
}

int tcp_user_write(tcp_connection_t *con, const uint8_t *user_buffer, int length)
{
	int res = -1;

	OS_SYS_ASSERT(0 != con);

	if (0 >= length)
	{
		return 0;
	}

	tcp_lock_connection(con);
	tcp_connection_reset_output(con); // Reset this here.
	if (((TCP_STATE_ESTABLISHED == con->state) || (TCP_STATE_CLOSE_WAIT == con->state)) && !con->shutdown_transmitter)
	{
		res = tcp_buffer_outgoing_data(con, user_buffer, length);
#if 0
		if ((0 < res) && (0 == con->bytes_awaiting_ack))
#else
		if ((0 != con->output_bytes_in_buffer) && (0 == con->bytes_awaiting_ack))
#endif
		{
			//con->retransmit_timer_ms = 0;
			con->out_flags = TCP_FLAG_ACK;
			tcp_transmit_data(con);
			con->retransmit_timer_ms = con->rto_ms;
		}
	}
	tcp_unlock_connection(con);

	return res;
}

int tcp_shutdown(tcp_connection_t *con)
{
	OS_SYS_ASSERT(0 != con);
	tcp_lock_connection(con);
	con->shutdown_transmitter = 1;
	if ((TCP_STATE_ESTABLISHED == con->state) || (TCP_STATE_CLOSE_WAIT == con->state))
	{
		if ((0 == con->output_bytes_in_buffer) && (0 == con->bytes_awaiting_ack))
		{
#if defined(NETWORK_VERBOSE)
			if (0 != (network_verbose & NETWORK_VERBOSE_TCP_OUTPUT))
			{
				PUTS("SHUTTING DOWN, Sending FIN\r\n");
			}
#endif
			con->out_flags = TCP_FLAG_ACK | TCP_FLAG_FIN;
			tcp_transmit_data(con);
			con->retransmit_timer_ms = con->rto_ms;

			switch(con->state)
			{
			case TCP_STATE_ESTABLISHED:
				tcp_change_state(con, TCP_STATE_FIN_WAIT1);
				con->timeout_timer_ms = 2 * TCP_MSL;
				break;
			case TCP_STATE_CLOSE_WAIT:
				tcp_change_state(con, TCP_STATE_LASTACK);
				con->timeout_timer_ms = 2 * TCP_MSL;
				break;
			default:
				break;
			}
		}
	}
	tcp_unlock_connection(con);
	return 0;
}

// Start the connect handshake by by sending SYN to the peer.
int tcp_user_initiate_connect(tcp_connection_t *con, const ip_address_t *peer_address, uint16_t peer_port, int is_ipv6)
{
	int res = 0;
	network_interface_t *net;

	OS_SYS_ASSERT(0 != con);

	net = network_get_suitable_interface(&(con->connection_details.our_ip), peer_address, is_ipv6);
	OS_SYS_ASSERT(0 != net);

#if defined(NETWORK_VERBOSE_ROUTING)
	if (0 != (network_verbose & NETWORK_VERBOSE_ROUTING))
	{
		print_any_ip_address(peer_address,"Peer");
		PRINTF("%s(): Interface = %s\r\n", __FUNCTION__, net->net_name);

	}
#endif

	tcp_lock_connection(con);

	con->connection_details.net = net;

#if defined(NETWORK_ETHERNET_SUPPORTED)
	con->connection_details.our_mac = net->net_my_hw_addr;
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	if (is_ipv6)
	{
		con->connection_details.is_ipv6 = 1;
		if (IP_EQ(IP_ADDRESS_ZERO, con->connection_details.our_ip))
		{
			con->connection_details.our_ip = *ipv6_choose_our_address(con->connection_details.net, peer_address);
		}
		con->connection_details.peer_ip = *peer_address;
		con->connection_details.payload_offset = net->net_hw_header_size + net->net_ip6_header_size;
		con->connection_details.type = ETHERTYPE_IPV6;
	}
	else
	{
#else
#endif
#if defined(NETWORK_IPV4_SUPPORTED)
		con->connection_details.is_ipv6 = 0;
		if (IP_EQ(IP_ADDRESS_ZERO, con->connection_details.our_ip))
		{
			SET_IPv4_Addr(con->connection_details.our_ip, net->net_my_ip_addr);
		}
		SET_IPv4_Addr(con->connection_details.peer_ip, IPv4_Addr(*peer_address));
		con->connection_details.payload_offset = net->net_hw_header_size + net->net_ip4_header_size;
		con->connection_details.type = ETHERTYPE_IP;
#else
		res = -1;
#endif
#if defined(NETWORK_IPV6_SUPPORTED)
	}
#endif

	if (0 == res)
	{
		con->connection_details.peer_port = peer_port;
#if defined(NETWORK_ETHERNET_SUPPORTED)
		if (NetIF_Ethernet == net->interface_type)
		{
			res = fill_in_destination_hardware_address(&(con->connection_details), ARP_RESPONSE_TIMEOUT_MS);

#if defined(NETWORK_VERBOSE_ROUTING)
			if (0 != (network_verbose & NETWORK_VERBOSE_ROUTING))
			{
				PRINTF("%s(): fill_in_destination_hardware_address() has returned = %d\r\n", __FUNCTION__, res);
				print_mac_address(con->connection_details.peer_mac.bytes, "Peer");
			}
#endif
		}
#endif
	}

	if (0 == res)
	{
#if defined(TCP_ALLOW_TIMESTAMPS)
		con->use_timestamps = 1;
#endif
		tcp_send_syn(con);
		tcp_change_state(con, TCP_STATE_SYN_SENT);
		con->retransmit_timer_ms = con->rto_ms;
		con->timeout_timer_ms = TCP_CONNECTION_ESTABLISH_MS;
	}
	tcp_unlock_connection(con);
	return res;
}
#endif

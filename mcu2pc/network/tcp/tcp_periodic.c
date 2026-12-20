/*
* tcp_periodic.c
*
*  Created on: Nov 16, 2020
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2020-2025.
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
#if defined(NETWORK_TCP_SUPPORTED)
#include <tcp.h>
#include <tcp_internals.h>
#include <net_interface.h>
#include <os_sys.h>
#include <printing.h>
#include <tl_xmit_buffer.h>
#include <network_buffers.h>
// ---------------------------------------------------------------------------
int tcp_transmit_packet(tcp_connection_t *con, uint8_t *buffer, int len)
{
	int res;
	res = NetInterface_Transmit_DataPacket(&(con->connection_details), buffer, len, NETWORK_USE_DEFAULT_TIMEOUT);
	NetStats.tcp_tx++;
	return (0 > res) ? -1 : 0;
}

int tcp_transmit_buffer(tcp_connection_t *con, buffer_header_t *mb)
{
	int res = NetInterface_Transmit_Buffer(&(con->connection_details), mb, NETWORK_USE_DEFAULT_TIMEOUT);
	NetStats.tcp_tx++;
	return (0 > res) ? -1 : 0;
}

int tcp_transmit_data(tcp_connection_t *con)
{
	int res;
	int len;
	uint8_t *buffer;
	buffer_header_t *mb;

	mb = GetNetworkTransmitBuffer(con->connection_details.net, OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return -1;
	}

	buffer = mb->data;
	len = tcp_prepare_buffer(con, buffer + con->connection_details.payload_offset);
	len += add_ip_and_hardware_headers(buffer, &(con->connection_details), len);

#if defined(NETWORK_VERBOSE_TCP_OUTPUT)
	if (0 != (network_verbose & NETWORK_VERBOSE_TCP_OUTPUT))
	{
		PRINTF("tcp_transmit_data(): len = %u\r\n", len);
		print_all_low_level_headers(con->connection_details.net, buffer);
		HEXDUMP(buffer, len);
	}
#endif
	mb->data_length = len;
	res = tcp_transmit_buffer(con, mb);
	return res;
}

int tcp_send_syn(tcp_connection_t *con)
{
	int res, len;
	uint8_t *buffer;
	buffer_header_t *mb;

	mb = GetNetworkTransmitBuffer(con->connection_details.net, OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return -1;
	}

	buffer = mb->data;
	tcp_segment_header_t *oh = (tcp_segment_header_t *)(buffer + con->connection_details.payload_offset);
	con->out_flags = TCP_FLAG_SYN;
	len = create_sync_header(con, oh, con->out_flags, con->mss);
	len += add_ip_and_hardware_headers(buffer, &(con->connection_details), len);
#if defined(NETWORK_VERBOSE_TCP_OUTPUT)
	if (0 != (network_verbose & NETWORK_VERBOSE_TCP_OUTPUT))
	{
		PRINTF("send_syn() len = %u\r\n", len);
		print_all_low_level_headers(con->connection_details.net, buffer);
		HEXDUMP(buffer, len);
	}
#endif
	mb->data_length = len;
	res = tcp_transmit_buffer(con, mb);
	return res;
}

int tcp_send_probe(tcp_connection_t *con)
{
	int res, len;
	uint8_t *buffer;
	buffer_header_t *mb;

	mb = GetNetworkTransmitBuffer(con->connection_details.net, OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return -1;
	}

	buffer = mb->data;
	tcp_segment_header_t *oh = (tcp_segment_header_t *)(buffer + con->connection_details.payload_offset);
	con->out_flags = TCP_FLAG_ACK;
	len = create_probe_header(con, oh);
	len += add_ip_and_hardware_headers(buffer, &(con->connection_details), len);
#if defined(NETWORK_VERBOSE_TCP_OUTPUT)
	if (0 != (network_verbose & NETWORK_VERBOSE_TCP_OUTPUT))
	{
		PRINTF("tcp_send_probe() len = %u\r\n", len);
		print_all_low_level_headers(con->connection_details.net, buffer);
		HEXDUMP(buffer, len);
	}
#endif
	mb->data_length = len;
	res = tcp_transmit_buffer(con, mb);
	return res;
}

int tcp_send_reset(tcp_connection_t *con)
{
	int res, len;
	uint8_t *buffer;
	buffer_header_t *mb;

	mb = GetNetworkTransmitBuffer(con->connection_details.net, OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return -1;
	}

	buffer = mb->data;
	tcp_segment_header_t *oh = (tcp_segment_header_t *)(buffer + con->connection_details.payload_offset);
	con->out_flags = TCP_FLAG_RST|TCP_FLAG_ACK;
	len = create_tcp_segment_header(&(con->connection_details), oh, 0, con->out_flags, 0, con->our_seqno, con->their_seqno);;
	len += add_ip_and_hardware_headers(buffer, &(con->connection_details), len);
	mb->data_length = len;
	res = tcp_transmit_buffer(con, mb);
	return res;
}

// Do something to terminate a connection
// e.g. in situations when the other side seems unresponsive and we have timed out.
// 2024-11-26
//
int tcp_terminate_connection_unexpectedly(tcp_connection_t *con)
{
	tcp_send_reset(con);
	tcp_change_state(con, TCP_STATE_CLOSED);
	con->newly_established = 0;	// Even if it was a new connection, just get rid of it, do NOT pass it to accept().
	tcp_connection_signal_input(con);
	tcp_connection_signal_output(con);
	return 0;
}

int tcp_decrease_remaining_timeout(uint32_t *timeout, uint32_t delta)
{
	if (*timeout <= delta)
	{
		*timeout = 0;
		return 1;
	}

	*timeout -= delta;
	return 0;
}

// Handle lingering.
//
int tcp_handle_linger(tcp_connection_t *con, uint32_t delta_ms)
{
	int expired;
	if (con->user_close && con->linger)
	{
		expired = tcp_decrease_remaining_timeout(&(con->linger_timeout_ms), delta_ms);
		if (expired)
		{
			if ((TCP_STATE_TIME_WAIT != con->state) && (TCP_STATE_LASTACK != con->state))
			{
				tcp_send_reset(con);
			}
			tcp_change_state(con, TCP_STATE_CLOSED);
			tcp_cleanup_connection_structure(con);
			tcp_connection_signal_input(con);
			tcp_connection_signal_output(con);
			return 1;
		}
	}
	return 0;
}

// Run this periodically to handle retransmissions, timeouts, etc.
// Returns the number of connections that are active and may need attention in the near future (before the peer does something).
//
// It is a gigantic switch() statement which is a bit weird, but unless it gets too messy to read there is no particular
// pressure to refactor it (and e.g. move each case into a separate function).
//
int tcp_tick(uint32_t delta_ms)
{
	int i;
	tcp_connection_t *con;
	int expired;
	int active = 0; // Count the connections that have some ongoing activity.

	for (i = 0; i < MAX_NUMBER_OF_TCP_CONNECTIONS; i++)
	{
		con = &tcp_connections[i];

		if (!con->in_use)
		{
			continue;
		}

		tcp_lock_connection(con);
#if 0
		PRINTF("tcp_slow_tick() state = %u, timeout timer = %u, retransmit_count = %u, retransmit timeout = %u, output = %u, user_close = %u\r\n\r\n", con->state, con->timeout_timer_ms, con->retransmit_count, con->retransmit_timer_ms, con->output_bytes_in_buffer, con->user_close);
#endif
		switch(con->state)
		{
		case TCP_STATE_CLOSED:
			if (con->incoming || con->user_close)
			{
				// If the connection is in the closed state and the user has also called close on it, recycle it.
				// If the socket was still not picked up by accept() and it is already closed, just clean it up anyway
				// to free up resources associated with it.
				tcp_cleanup_connection_structure(con);
			}
			break;

		case TCP_STATE_SYN_SENT:
			active++; // SYN_SENT means we are trying to connect, we need to actively retransmit or time out.
			expired = tcp_decrease_remaining_timeout(&(con->timeout_timer_ms), delta_ms);
			if (expired)
			{
#if defined(NETWORK_VERBOSE_TCP_STATE)
				if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
				{
					PRINTF("TCP: Connection timer has expired during connect [%u] .\r\n", tcp_index_of_connection(con));
				}
#endif
				// Here we are still inside connect, so resources are not freed here.
				tcp_change_state(con, TCP_STATE_CLOSED);
			}
			else
			{
				expired = tcp_decrease_remaining_timeout(&(con->retransmit_timer_ms), delta_ms);
				if (expired)
				{
					con->retransmit_count++;
					tcp_send_syn(con);
					tcp_back_off_rto(con);
					con->retransmit_timer_ms = con->rto_ms;
				}
			}
			break;

		case TCP_STATE_SYN_RECEIVED:
			active++; // SYN_RECEIVED means someone is in the process of trying to connect to us,
			          // it qualifies as something that needs attention in the near future.
			if (con->user_close) // User has already closed the socket.
			{
				con->out_flags = TCP_FLAG_ACK | TCP_FLAG_FIN;
				tcp_transmit_data(con);
				tcp_change_state(con, TCP_STATE_FIN_WAIT1);
				con->retransmit_timer_ms = con->rto_ms;
				con->timeout_timer_ms = 2 * TCP_MSL;
			}
			else
			{
				expired = tcp_decrease_remaining_timeout(&(con->timeout_timer_ms), delta_ms);
				if (expired)
				{
#if defined(NETWORK_VERBOSE_TCP_STATE)
					if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
					{
						PRINTF("TCP: Connection timer has expired for incoming connection [%u] -- terminating it.\r\n", tcp_index_of_connection(con));
					}
#endif
					tcp_terminate_connection_unexpectedly(con); // 2024-11-26
					//tcp_cleanup_connection_structure(con);
				}
			}
			break;

		case TCP_STATE_CLOSE_WAIT:
		case TCP_STATE_ESTABLISHED:
			// PRINTF("tcp_slow_tick() state = %u retransmit_count = %u retransmit timeout = %u output = %u user_close = %u\r\n\r\n", con->state, con->retransmit_count, con->retransmit_timer_ms, con->output_bytes_in_buffer, con->user_close);

			if (tcp_handle_linger(con, delta_ms))
			{
				break;
			}

			if (0 != con->output_bytes_in_buffer)
			{
				active++; // There are output bytes waiting for transmission, this connection is active.
				// If there is a segment still awaiting ACK only transmit data if the retransmission timer has expired, otherwise just send it.
				expired = 1;
				if (con->bytes_awaiting_ack > 0)
				{
					expired = tcp_decrease_remaining_timeout(&(con->retransmit_timer_ms), delta_ms);
				}

				if (expired)
				{
					if (con->last_seqno == con->our_seqno) 	// Actually retransmitting, we are at the same point as last time.
					{
						con->retransmit_count++;
						tcp_back_off_rto(con);
#if defined(NETWORK_VERBOSE_TCP_RETRANSMISSION)
						if (0 != (network_verbose & NETWORK_VERBOSE_TCP_RETRANSMISSION))
						{
							PRINTF("Retransmitting[%u] %u #%u\r\n", tcp_index_of_connection(con), con->our_seqno, con->retransmit_count);
						}
#endif
						if (con->retransmit_count >= 16)
						{
							// Not sure what to do here. /** TODO **/
							// The other side appears to be dead.
							// Bail out, send a reset, and the close on our side.
#if defined(NETWORK_VERBOSE)
							if (0 != (network_verbose & (NETWORK_VERBOSE_TCP_STATE| NETWORK_VERBOSE_TCP_INTERACTION)))
							{
								PRINTF("The other side seems to be dead [%u], bailing out.\r\n", tcp_index_of_connection(con));
							}
#endif
							tcp_terminate_connection_unexpectedly(con); // 2024-11-26
							// tcp_send_reset(con);
							// tcp_change_state(con, TCP_STATE_CLOSED);
							// con->connection_reset = 1;
							// tcp_connection_signal_input(con);
							// tcp_connection_signal_output(con);
							break;
						}
					}
					else // Just a normal transmit.
					{
						con->retransmit_count = 0;
					}
					// con->retransmit_seqno = con->our_seqno;
					con->out_flags = TCP_FLAG_ACK;
					tcp_transmit_data(con);
					con->retransmit_timer_ms = con->rto_ms;
				}
			}
			else // Output buffer is empty.
			{
				expired = tcp_decrease_remaining_timeout(&(con->retransmit_timer_ms), delta_ms);
				// PRINTF("f = %u\r\n", f);
				if (expired)
				{
					if ((con->user_close) || (con->shutdown_transmitter)) // User has already closed the socket or at least shut down the transmit side.
					{
						active++; // No more output, but we are trying to close, it means activity.
						con->out_flags = TCP_FLAG_ACK | TCP_FLAG_FIN;
						tcp_transmit_data(con);
						switch(con->state)
						{
						case TCP_STATE_ESTABLISHED:
							tcp_change_state(con, TCP_STATE_FIN_WAIT1);
							// We do NOT want to wait forever in FIN_WAIT1, so set a timeout in case the peer just disappears.
							// This may not be what TCP normally does, but we don't have infinite resources to accumulate dead sockets.
							con->timeout_timer_ms = 2 * TCP_MSL;
							break;
						case TCP_STATE_CLOSE_WAIT:
							tcp_change_state(con, TCP_STATE_LASTACK);
							// We do NOT want to wait forever in LASTACK, so set a timeout in case the peer just disappears.
							// This may not be what TCP normally does, but we don't have infinite resources to accumulate dead sockets.
							con->timeout_timer_ms = 2 * TCP_MSL;
							break;
						default:
							break;
						}
					}
					else // User hasn't closed yet.
					{
						if ((TCP_STATE_CLOSE_WAIT == con->state) && con->incoming && (0 == con->input_bytes_in_buffer))
						{
							// This is a socket that a client has connected to and then disconnected from it without sending us any data
							// before accept() would have passed it to the application level.
							// Just proceed to close it anyway in order to free up resources.
							active++; // No more output, but we are trying to close, it means activity.
							con->out_flags = TCP_FLAG_ACK | TCP_FLAG_FIN;
							tcp_transmit_data(con);
							tcp_change_state(con, TCP_STATE_LASTACK);
							con->timeout_timer_ms = 2 * TCP_MSL;
							break;
						}
#if defined(TCP_KEEPALIVE)
						if (con->keep_alive)
						{
							if (con->keepalive_idle < (OS_SYS_TICKS_TO_SECONDS(OS_SYS_GET_TIME_TICKS()) - con->last_input))
							{
								if (con->retransmit_count > con->keepalive_retries)
								{
									// We are fresh out of keep alive retries, just close the socket.
									tcp_terminate_connection_unexpectedly(con); // 2024-11-26
									// tcp_change_state(con, TCP_STATE_CLOSED);
								}
								else
								{
									active++; // No real activity, but we are probing, so consider it as an activity.
									tcp_send_probe(con);
									con->retransmit_count++;
									con->retransmit_timer_ms = 1000 * con->keepalive_interval;
								}
								break;
							}
							else
							{
								con->retransmit_count = 0;
							}
						}
#endif
					}
					con->retransmit_timer_ms = con->rto_ms;
				}
			}
			break;

		case TCP_STATE_FIN_WAIT1:
			if (tcp_handle_linger(con, delta_ms))
			{
				break;
			}

			active++; // We may need to do retransmissions, so there is activity.
			expired = tcp_decrease_remaining_timeout(&(con->timeout_timer_ms), delta_ms);
			if (expired)
			{
#if defined(NETWORK_VERBOSE_TCP_STATE)
				if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
				{
					PRINTF("TCP: Timed out in FIN_WAIT1, [%u].\r\n", tcp_index_of_connection(con));
				}
#endif
				tcp_change_state(con, TCP_STATE_TIME_WAIT); // Have no idea where to go here, time wait seems to be as good as any state. /** TODO **/
				con->timeout_timer_ms = 2 * TCP_MSL;
				break;
			}

			expired = tcp_decrease_remaining_timeout(&(con->retransmit_timer_ms), delta_ms);
			if (expired)
			{
				con->out_flags = TCP_FLAG_ACK | TCP_FLAG_FIN;
				con->retransmit_count++;
				tcp_transmit_data(con);
				tcp_back_off_rto(con);
				con->retransmit_timer_ms = con->rto_ms;
			}
			break;

		case TCP_STATE_FIN_WAIT2:
			if (tcp_handle_linger(con, delta_ms))
			{
				break;
			}

			expired = tcp_decrease_remaining_timeout(&(con->timeout_timer_ms), delta_ms);
			if (expired)
			{
#if defined(NETWORK_VERBOSE_TCP_STATE)
				if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
				{
					PRINTF("TCP: Timed out in FIN_WAIT2, [%u].\r\n", tcp_index_of_connection(con));
				}
#endif
				tcp_change_state(con, TCP_STATE_TIME_WAIT); // Have no idea where to go here, time wait seems to be as good as any state. /** TODO **/
				con->timeout_timer_ms = 2 * TCP_MSL;
				break;
			}
			break;

		case TCP_STATE_CLOSING:
			if (tcp_handle_linger(con, delta_ms))
			{
				break;
			}

			active++; // We may need to do retransmissions, so there is activity.
			expired = tcp_decrease_remaining_timeout(&(con->timeout_timer_ms), delta_ms);
			if (expired)
			{
#if defined(NETWORK_VERBOSE_TCP_STATE)
				if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
				{
					PRINTF("TCP: Timed out in CLOSING state, [%u].\r\n", tcp_index_of_connection(con));
				}
#endif
				tcp_change_state(con, TCP_STATE_TIME_WAIT);
				con->timeout_timer_ms = 2 * TCP_MSL;
				break;
			}

			expired = tcp_decrease_remaining_timeout(&(con->retransmit_timer_ms), delta_ms);
			if (expired)
			{
				con->out_flags = TCP_FLAG_ACK | TCP_FLAG_FIN;
				tcp_transmit_data(con);
				con->retransmit_count++;
				tcp_back_off_rto(con);
				con->retransmit_timer_ms = con->rto_ms;
			}
			break;

		case TCP_STATE_TIME_WAIT:
			if (tcp_handle_linger(con, delta_ms))
			{
				break;
			}

			expired = tcp_decrease_remaining_timeout(&(con->timeout_timer_ms), delta_ms);
			if (expired)
			{
				// Time wait is over, get rid of the data associated with this connection.
				// This puts the connection structure to the 'CLOSED' state.
				if (con->user_close) // User has already closed the socket, just clean up.
				{
#if defined(NETWORK_VERBOSE_TCP_STATE)
					if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
					{
						PRINTF("TCP: Time Wait has expired recycling connection structure [%u].\r\n", tcp_index_of_connection(con));
					}
#endif

					tcp_cleanup_connection_structure(con);
				}
				else
				{
#if defined(NETWORK_VERBOSE_TCP_STATE)
					if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
					{
						PRINTF("TCP: Time Wait has expired closing connection [%u].\r\n", tcp_index_of_connection(con));
					}
#endif
					// Mark the socket as closed, but don't free resources until the user closes it.
					tcp_change_state(con, TCP_STATE_CLOSED);
					tcp_connection_signal_input(con);
					tcp_connection_signal_output(con);
				}
			}
			break;

		case  TCP_STATE_LASTACK:
			if (tcp_handle_linger(con, delta_ms))
			{
				break;
			}

			active++; // We may need to do retransmissions, so there is activity.
			expired = tcp_decrease_remaining_timeout(&(con->timeout_timer_ms), delta_ms);
			if (expired)
			{
				if (con->user_close) // User has already closed the socket, just clean up.
				{
#if defined(NETWORK_VERBOSE_TCP_STATE)
					if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
					{
						PRINTF("TCP: Timeout in LASTACK, recycling connection structure [%u].\r\n", tcp_index_of_connection(con));
					}

#endif
					tcp_cleanup_connection_structure(con);
				}
				else
				{
#if defined(NETWORK_VERBOSE_TCP_STATE)
					if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
					{
						PRINTF("TCP: Timeout in LASTACK, closing connection [%u].\r\n", tcp_index_of_connection(con));
					}
#endif
					tcp_change_state(con, TCP_STATE_CLOSED);
					tcp_connection_signal_input(con);
					tcp_connection_signal_output(con);
				}
				break;
			}

			expired = tcp_decrease_remaining_timeout(&(con->retransmit_timer_ms), delta_ms);
			if (expired)
			{
				con->out_flags = TCP_FLAG_FIN | TCP_FLAG_ACK;
				tcp_transmit_data(con);
				con->retransmit_count++;
				tcp_back_off_rto(con);
				con->retransmit_timer_ms = con->rto_ms;
			}
			break;

		default:
			break;
		}
		tcp_unlock_connection(con);
	}
	// PRINTF("tcp_tick() = %d\r\n", active);
	return active;
}

OS_SYS_Time tcp_last_tick = 0; // Time stamp of the last tick.

// Return values:
// -2: Network is down.
// -1: Tick function has not run (too early). This is not an error condition.
//  0 and positive values: The number of connections that need checking in the near future even if the peer does not send anything.
//                         It does not include keep alives in the future (not yet started probing), but it includes
//                         everything that may need a retransmission.
//                         The plan is that once the kinks are worked out if the return value is zero
//                         it should be safe to skip calling tcp_periodic()
//                         for some time and go into some sort of long term sleep until there is actual activity.
//
int tcp_periodic(void)
{
	int res = -1;
	OS_SYS_Time t = OS_SYS_GET_TIME_TICKS();
	OS_SYS_Time dt = t - tcp_last_tick;
	uint32_t delta_ms = OS_SYS_TICKS_TO_MS(dt);

	if (delta_ms >= 2)
	{
		res = tcp_tick(delta_ms);
		tcp_last_tick = OS_SYS_GET_TIME_TICKS();
	}
	return res;
}

int tcp_periodic_init(void)
{
	// network_verbose |= NETWORK_VERBOSE_TCP_RETRANSMISSION;
	return 0;
}
#endif

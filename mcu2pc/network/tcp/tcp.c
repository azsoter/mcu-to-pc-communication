/*
* tcp.c
*
*  Created on: Nov 11, 2020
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

// References:
// https://www.ietf.org/rfc/rfc793.txt
// https://datatracker.ietf.org/doc/html/rfc9293

#include <network.h>
#include <tcp.h>
#include <printing.h>
#include <string.h>
#include <tcp_internals.h>

#if defined(NETWORK_IPV6_SUPPORTED)
#include <ipv6.h>
#endif

#if defined(NETWORK_TCP_SUPPORTED)
#if defined(NETWORK_VERBOSE)
const char *tcp_state_names[]= { "CLOSED", "LISTEN", "SYN SENT", "SYN RECEIVED", "ESTABLISHED", "FIN WAIT 1", "FIN WAIT 2", "CLOSING", "TIME WAIT", "CLOSE WAIT", "LAST ACK" };

const char *tcp_get_state_name(tcp_state_t state)
{
	return (state <= TCP_STATE_LASTACK) ? tcp_state_names[state] : "????";
}

void print_tcp_segment_header(tcp_segment_header_t *tcph, char *label)
{
	uint16_t flags = ntohs(tcph->flags);
	uint16_t data_offset = (flags & TCP_FLAG_DO_MASK) >> TCP_FLAG_DO_SHIFT;
	flags = (flags & TCP_FLAG_FLAGS_MASK);
	PRINTF("\r\n%s [%010u] --\r\nTCP Source port = %u\r\n",label, OS_SYS_GET_TIME_TICKS(), ntohs(tcph->source_port));
	PRINTF("TCP Destination port = %u\r\n", ntohs(tcph->destination_port));
	PRINTF("TCP SEQ Number = %u TCP ACK number = %u\r\n", ntohl(tcph->sequence_number), ntohl(tcph->acknowledgement_number));
	PRINTF("TCP Windows Size = 0x%04x\r\n", ntohs(tcph->window_size));
	PRINTF("TCP Data Offset = %u (%u bytes) Flags = 0x%04x\r\n", data_offset, 4 * data_offset , flags);
	PRINTF("TCP Checksum = 0x%04x Urgent Pointer = 0x%04x\r\n--\r\n", ntohs(tcph->checksum), ntohs(tcph->urgent_pointer));
}
#endif

// This technically should be milliseconds since midnight or something like that.
// But at this point we don't have the real time, so just use milliseconds since last boot.
uint32_t tcp_timestamp_time(void)
{
	OS_SYS_Time t = OS_SYS_GET_TIME_TICKS();
	return (uint32_t)(OS_SYS_TICKS_TO_MS(t));
}

#if defined(TCP_ALLOW_TIMESTAMPS)
// Place the TCP timestamp option to the space provided.
int tcp_add_timestamp(uint8_t *op, uint32_t their_timestamp)
{
	uint32_t our_timestamp;

	*op++ = TCP_OPTION_NOOP;
	*op++ = TCP_OPTION_NOOP;
	*op++ = TCP_OPTION_TIMESTAMP;
	*op++ = 10; // The length of a TCP timestamp.
	our_timestamp = tcp_timestamp_time();
	((uint32_t *)op)[0] = htonl(our_timestamp);
	((uint32_t *)op)[1] = htonl(their_timestamp);
	return 10 + 2; // size of the timestamp plus the padding bytes we have put in.
}
#endif

int tcp_add_default_options(tcp_connection_t *con, uint8_t *options)
{
	int options_length = 0;
#if defined(TCP_ALLOW_TIMESTAMPS)
	if (con->use_timestamps)
	{
		options_length = tcp_add_timestamp(options, con->their_timestamp);
		while (0 != (options_length & 3))
		{
			options[options_length++] = TCP_OPTION_END;
		}
	}
#endif
	return options_length;
}

int create_tcp_segment_header(const network_packet_info_t *np, tcp_segment_header_t *oh, uint16_t extra_options_length, uint32_t flags, uint16_t win, uint32_t seq, uint32_t ack)
{
	uint16_t data_offset = (sizeof(tcp_segment_header_t)  + extra_options_length) / 4;
	uint16_t out_flags = (TCP_FLAG_DO_MASK & (data_offset << TCP_FLAG_DO_SHIFT)) | (flags & TCP_FLAG_FLAGS_MASK);

	oh->source_port = htons(np->our_port);
	oh->destination_port = htons(np->peer_port);
	oh->sequence_number = htonl(seq);
	oh->acknowledgement_number = htonl(ack);
	oh->window_size = htons(win);
	oh->flags = htons(out_flags);
	oh->checksum = 0; // Will be filled by HW, or by software later.
	oh->urgent_pointer = 0;
#if defined(NETWORK_VERBOSE_TCP_TRAFFIC)
	if (0 != (network_verbose & NETWORK_VERBOSE_TCP_TRAFFIC))
	{
		print_tcp_segment_header(oh, "Outgoing");
	}
#endif
	return data_offset * 4;
}

int create_ack_header(tcp_connection_t *con, tcp_segment_header_t *oh)
{
	int options_length = tcp_add_default_options(con, (uint8_t *)(oh + 1));
	con->out_flags |= TCP_FLAG_ACK;
	return create_tcp_segment_header(&(con->connection_details), oh, options_length, con->out_flags, tcp_get_window_size(con), con->our_seqno, con->their_seqno);
}

int create_probe_header(tcp_connection_t *con, tcp_segment_header_t *oh)
{
	int options_length = tcp_add_default_options(con, (uint8_t *)(oh + 1));
	con->out_flags |= TCP_FLAG_ACK;
	return create_tcp_segment_header(&(con->connection_details), oh, options_length, con->out_flags, tcp_get_window_size(con), con->our_seqno - 1, con->their_seqno);
}

int create_sync_header(tcp_connection_t *con, tcp_segment_header_t *oh, uint16_t flags, uint16_t win)
{
	uint8_t *p;
	int options_length;
	p = (uint8_t *)(oh + 1);
	uint16_t tcp_mss = network_MDDS(&(con->connection_details)) - sizeof(tcp_segment_header_t);

	*p++ = TCP_OPTION_MSS;
	*p++ = 4;
	*p++ = (uint8_t)(0xFF & (tcp_mss >> 8));
	*p++ = (uint8_t)(0xFF & tcp_mss);

	options_length = 4 + tcp_add_default_options(con, (uint8_t *)(oh + 1) + 4);
	con->last_data_transmit_time_ms = tcp_timestamp_time();
	return create_tcp_segment_header(&(con->connection_details), oh, options_length, flags, win, con->our_seqno, con->their_seqno);
}

int tcp_prepare_buffer(tcp_connection_t *con, uint8_t *buffer)
{
	int total_length;
	int data_len = 0;
	int header_len;
	tcp_segment_header_t *oh = (tcp_segment_header_t *)buffer;
	int options_length = tcp_add_default_options(con, (uint8_t *)(oh + 1));
	uint8_t *payload = buffer + sizeof(tcp_segment_header_t) + options_length;

	if ((TCP_STATE_ESTABLISHED == con->state) || (TCP_STATE_CLOSE_WAIT == con->state)) // Don't send anything before we are connected or after we are shut down.
	{
		data_len = (con->mss < con->their_window_size) ? con->mss : con->their_window_size;
		// data_len -= options_length; /* This should be taken care of by adjusting MSS. */
		data_len = (0 != data_len) ? data_len : 1; // If data_len was 0 because the peer had a zero sized window still try to send one byte.
		data_len = tcp_retrieve_outgoing_data(con, payload, data_len);
		if (data_len == con->output_bytes_in_buffer)
		{
			con->out_flags |= TCP_FLAG_PSH;
		}
	}

	header_len = create_tcp_segment_header(&(con->connection_details), oh, options_length, con->out_flags, tcp_get_window_size(con), con->our_seqno, con->their_seqno);

#if defined(NETWORK_VERBOSE_TCP_OUTPUT)
	if (0 != (network_verbose & (NETWORK_VERBOSE_TCP_TRAFFIC|NETWORK_VERBOSE_TCP_OUTPUT)))
	{
		PRINTF("tcp_prepare_buffer() data_len = %u, header_len = %u\r\n", data_len, header_len);
	}
#endif

	if (0 != data_len)
	{
		con->last_data_transmit_time_ms = tcp_timestamp_time();
	}
	con->last_seqno = con->our_seqno;
	total_length = header_len + data_len;

	OS_SYS_ASSERT(total_length <= network_MDDS(&(con->connection_details)));

	return total_length;
}

// Create a RESET in response to a certain incoming packet.
// This is mostly only used during negotiation.
int tcp_make_reset_response(const network_packet_info_t *np, tcp_segment_header_t *oh, const tcp_segment_header_t  *ih, int payload_length)
{
	uint16_t flags = ntohs(ih->flags) & TCP_FLAG_FLAGS_MASK;
	uint32_t ack_no = ntohl(ih->acknowledgement_number);
	uint32_t their_seqno = ntohl(ih->sequence_number);

	if (0 != (flags & TCP_FLAG_RST))
	{
		// Never respond to a reset with a reset.
		return 0;
	}

	if (payload_length > 0)
	{
		their_seqno += payload_length;
	}
	else
	{
		their_seqno += 1;
	}

	if (0 == (flags & TCP_FLAG_ACK))
	{
		ack_no = 0;
	}

	return create_tcp_segment_header(np, oh, 0, TCP_FLAG_RST|TCP_FLAG_ACK, 0, ack_no, their_seqno);
}

void tcp_change_state(tcp_connection_t *con, tcp_state_t new_state)
{
#if defined(NETWORK_VERBOSE_TCP_STATE)
	if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
	{
		PRINTF("TCP: State transition [%u] from %u (%s) ==> %u (%s)\r\n",
				tcp_index_of_connection(con), con->state, tcp_get_state_name(con->state), new_state, tcp_get_state_name(new_state));
	}
#endif
	con->state = new_state;
}

struct tcp_options
{
	uint32_t timestamp;
	uint32_t timestamp_echo;
	uint16_t mss;
	int		 has_mss:1;
	int		 has_timestamp:1;
};
typedef struct tcp_options tcp_options_t;
void process_tcp_options(const tcp_segment_header_t *tcph, int data_offset, tcp_options_t *options)
{
	uint8_t *p;
	unsigned int len;
	int i = sizeof(tcp_segment_header_t);

	//PUTS("process_tcp_options()\r\n");

	memset(options, 0, sizeof(tcp_options_t));

	if (sizeof(tcp_segment_header_t) >= data_offset)
	{
		return;
	}

	p = ((uint8_t *)tcph);

	while ((i < data_offset) && (0 != p[i]))
	{
		//PRINTF("Option byte[%d] = %u\r\n", i, p[i]);
		switch(p[i])
		{
		case TCP_OPTION_END:
			return;

		case TCP_OPTION_NOOP:
			i += 1;
			break;

		case TCP_OPTION_MSS:
			len = p[i + 1];
			if (4 != len)
			{
				// This is incorrect, bail out.
				return;
			}
			options->mss = (256 * p[i + 2]) + p[i + 3];
#if defined(NETWORK_VERBOSE_TCP_TRAFFIC)
			if (0 != (network_verbose & NETWORK_VERBOSE_TCP_TRAFFIC))
			{
				PRINTF("TCP Options: MSS = %u\r\n", options->mss);
			}
#endif
			i += len;
			options->has_mss = 1;
			break;

		case TCP_OPTION_TIMESTAMP:
			len = p[i + 1];
			if (10 != len)
			{
					// This is incorrect, bail out.
					return;
			}
			options->timestamp      = (0x100 * (0x100 * ((0x100 * p[i + 2]) + p[i + 3]) + p[i + 4])) + p[i + 5];
			options->timestamp_echo = (0x100 * (0x100 * ((0x100 * p[i + 6]) + p[i + 7]) + p[i + 8])) + p[i + 9];
#if defined(NETWORK_VERBOSE_TCP_TRAFFIC)
			if (0 != (network_verbose & NETWORK_VERBOSE_TCP_TRAFFIC))
			{
				PRINTF("TCP Options: Time stamp = %u Time stamp Echo = %u\r\n", options->timestamp, options->timestamp_echo);
			}
#endif
			i += len;
			options->has_timestamp = 1;
			break;

		default: // Just ignore all other options.
			len = p[i + 1];
			if (0 == len)
			{
				// Incorrect option, bail out.
				return;
			}
			i += len;
			break;
		}
	}
}

void tcp_adjust_mss(tcp_connection_t *con, const tcp_options_t *options)
{
	uint16_t tcp_mss = network_MDDS(&(con->connection_details)) - sizeof(tcp_segment_header_t);

	if (options->has_mss) // Only adjust if the peer actually asked for a certain MSS size.
	{
		if (options->mss >= tcp_mss)
		{
			// We only support the configured MSS, which should be about what we can send over Ethernet.
			con->mss = tcp_mss;
		}
		else
		{
			if (options->mss > TCP_MIN_MSS)
			{
				// Something small but reasonable, use the peer's MSS.
				con->mss = options->mss;
			}
			else
			{
				// An unreasonably small MSS has been requested.
				// It may not even work, but we should at least try to use some bare minimum.
				con->mss = TCP_MIN_MSS;
			}
		}
	}

#if defined(TCP_ALLOW_TIMESTAMPS)
	if (con->use_timestamps && options->has_timestamp)
	{
		con->mss -= 12; // The space consumed by adding a time stamp.
	}
#endif
}

//
// Keep in mind that the TCP terms sequence number and acknowledgment number swap their meaning depending on which side is
// sending and which is receiving, i.e. one side's acknowledgment corresponds to the other side's sequence number and vice versa.
// They are both sequence numbers this is why we keep them in fields named our_seqno and their_seqno inside out structure.
//
int process_tcp_packet(tcp_connection_t *con, network_packet_info_t *np, tcp_segment_header_t *tcph, int length, uint8_t *output, int output_length)
{
	tcp_segment_header_t *oh = (tcp_segment_header_t *)output;
	uint16_t flags = ntohs(tcph->flags);
	uint16_t data_offset = (flags & TCP_FLAG_DO_MASK) >> TCP_FLAG_DO_SHIFT;
	flags = (flags & TCP_FLAG_FLAGS_MASK);
	uint8_t *payload = ((uint8_t *)tcph) + (data_offset * 4);
	int payload_length = length - (data_offset *4);
	uint32_t seq_no = ntohl(tcph->sequence_number);
	uint32_t ack_no = ntohl(tcph->acknowledgement_number);
	int32_t ack_len;
	// uint16_t out_flags = 0;
	tcp_options_t incoming_options;
	int res;

	if (0 > payload_length)
	{
#if defined(NETWORK_VERBOSE_TCP_TRAFFIC)
		if (0 != (network_verbose & (NETWORK_VERBOSE_ERROR|NETWORK_VERBOSE_TCP_TRAFFIC)))
		{
			PRINTF("TCP packet is shorter than its header DO = %u len = %u\r\n", (data_offset * 4), length);
		}
#endif
		return -1;
	}

#if defined(NETWORK_VERBOSE_TCP_TRAFFIC)
	if (0 != (network_verbose & NETWORK_VERBOSE_TCP_TRAFFIC))
	{
		PRINTF("\r\nTCP: state=%u: %s flags=0x%04x\r\n", con->state, tcp_get_state_name(con->state), flags);
		PRINTF("TCP: seq_no=%u, their_seqno=%u\r\n", seq_no, con->their_seqno);
		PRINTF("TCP: ack_no=%u, our_seqno=%u\r\n", ack_no, con->our_seqno);
	}
#endif

	process_tcp_options(tcph, data_offset * 4, &incoming_options);

	if (incoming_options.has_timestamp)
	{
		con->their_timestamp = incoming_options.timestamp;
	}

	if (0 != (flags & TCP_FLAG_RST)) 	// Our connection is being reset by the peer.
	{
		if (TCP_STATE_LISTEN == con->state)
		{
			// In theory the peer should not be able to send a reset to a listening port
			// unless it is in error (e.g. intended to one of the accept()-ed sockets that has already been cleared out,
			// or a malicious attempt.
			PRINTF("TCP: Attempt to reset a listening connection [%u] port %u.\r\n", tcp_index_of_connection(con), con->connection_details.our_port);
			return -1;
		}

		// If the ACK bit is set, check if it ACK-ing the right segment.
		if ((0 != (flags & TCP_FLAG_ACK)) && !((ack_no >= con->our_seqno) && (ack_no <= (con->our_seqno + (con->bytes_awaiting_ack ? con->bytes_awaiting_ack : 1)))))
		{
#if defined(NETWORK_VERBOSE_TCP_RESET)
			if (0 != (network_verbose & NETWORK_VERBOSE_TCP_RESET))
			{
				PRINTF("TCP: Reset has been received on connection %u, but the acknowledgment number is wrong (%u != %u), not closing.\r\n", tcp_index_of_connection(con), ack_no, con->our_seqno);
			}
#endif
			return -1;
		}

#if defined(NETWORK_VERBOSE_TCP_RESET)
		if (0 != (network_verbose & NETWORK_VERBOSE_TCP_RESET))
		{
			PRINTF("TCP: Reset has been received on connection %u, closing it.\r\n", tcp_index_of_connection(con));
		}
#endif

		if ((con->incoming) || (con->user_close))
		{
			// This was an incoming connection before accept(), or before the connection was even established.
			// OR the user has already called close() on the socket and just some negotiation is going on when a reset came in.
			// Definitely need to clean up its resources since nobody is going to call close() on it.
			tcp_cleanup_connection_structure(con);
			con->in_use = 0;
		}
		else
		{
			/** TODO Check if we need to release resources here. **/
			// Just declare the connection closed, it will be cleaned up when the user calls close().
			tcp_change_state(con, TCP_STATE_CLOSED);
			con->connection_reset = 1;
			tcp_connection_signal_input(con);
			tcp_connection_signal_output(con);
		}
		return 0;
	}

	switch (con->state)
	{
	case TCP_STATE_CLOSED:
		break;

	case TCP_STATE_LISTEN:
		if (0 != (flags & TCP_FLAG_SYN))
		{
			if  (tcp_count_dependents(con) > con->backlog)
			{
#if defined(NETWORK_VERBOSE_TCP_INTERACTION) || defined(NETWORK_VERBOSE_ERROR)
				if (0 != (network_verbose & (NETWORK_VERBOSE_TCP_INTERACTION | NETWORK_VERBOSE_ERROR)))
				{
					PRINTF("TCP: Incoming connection to port %u is refused because of backlog limit.\r\n", con->connection_details.our_port);
				}
#endif

				// Pending connections have reached the backlog limit, simply refuse whatever the other side is trying to request.
				return create_tcp_segment_header(np, oh, 0, TCP_FLAG_RST|TCP_FLAG_ACK, 0, con->our_seqno, seq_no + 1);
			}

			tcp_connection_t *c = grab_an_unused_tcp_connection();

			if (0 == c)
			{
#if defined(NETWORK_VERBOSE)
				if (0 != (network_verbose & (NETWORK_VERBOSE_TCP_INTERACTION | NETWORK_VERBOSE_ERROR)))
				{
					PUTS("TCP: Incoming connection: Failed to find a free connection (socket) structure.\r\n");
				}
#endif
				// We ran out of connection structures, simply refuse whatever the other side is trying to request.
				return create_tcp_segment_header(np, oh, 0, TCP_FLAG_RST|TCP_FLAG_ACK, 0, con->our_seqno, seq_no + 1);
			}
			tcp_lock_connection(c);
			c->their_seqno = seq_no + 1;
#if defined(TCP_ALLOW_TIMESTAMPS)
			if (incoming_options.has_timestamp)
			{
				c->use_timestamps = 1;
				c->their_timestamp = incoming_options.timestamp;
			}
			else
			{
				c->use_timestamps = 0;
			}
#endif
			c->linger_timeout_ms = con->linger_timeout_ms;
			c->linger = con->linger;
#if defined(TCP_KEEPALIVE)
			c->keep_alive = con->keep_alive;
			c->keepalive_idle = con->keepalive_idle;
			c->keepalive_interval = con->keepalive_interval;
			c->keepalive_retries = con->keepalive_retries;
#endif
			c->connection_details = con->connection_details;
			c->connection_details.peer_ip = np->peer_ip;
			c->connection_details.peer_port = np->peer_port;
#if defined(NETWORK_ETHERNET_SUPPORTED)
			c->connection_details.peer_mac = np->peer_mac;
			c->connection_details.our_mac = np->our_mac;
#endif
			c->connection_details.our_ip = np->our_ip;
			c->connection_details.type = np->type;
			c->connection_details.net = np->net;
			tcp_adjust_mss(c, &incoming_options);

#if defined(NETWORK_IPV6_SUPPORTED)
			if (np->is_ipv6)
			{
				c->connection_details.is_ipv6 = 1;
				c->connection_details.payload_offset = c->connection_details.net->net_hw_header_size + c->connection_details.net->net_ip6_header_size;
			}
			else
			{
				c->connection_details.is_ipv6 = 0;
				c->connection_details.payload_offset = c->connection_details.net->net_hw_header_size + c->connection_details.net->net_ip4_header_size;
			}
#else

			c->connection_details.payload_offset = c->connection_details.net->net_hw_header_size + c->connection_details.net->net_ip4_header_size;
#endif
			c->retransmit_timer_ms = c->rto_ms;
			c->timeout_timer_ms = TCP_CONNECTION_ESTABLISH_MS;
			tcp_change_state(c, TCP_STATE_SYN_RECEIVED);
#if defined(NETWORK_VERBOSE_TCP_STATE)
			if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
			{
				print_ip_address(c->connection_details.our_ip, "Our");
				print_ip_address(c->connection_details.peer_ip, "Peer");
				PRINTF("Our Port: %u, Peer Port: %u\r\n", c->connection_details.our_port, c->connection_details.peer_port);
			}
#endif
			c->incoming = 1;
			res = create_sync_header(c, oh, TCP_FLAG_SYN|TCP_FLAG_ACK, c->mss);
			tcp_unlock_connection(c);
			return res;
		}
		else
		{
			// return tcp_conditionally_make_reset(np, tcph, length, oh);
			return tcp_make_reset_response(np, oh, tcph, payload_length);
		}
		break;

	case TCP_STATE_SYN_SENT:
		if (0 != (flags & TCP_FLAG_SYN))
		{
			if (0 != (flags & TCP_FLAG_ACK))
			{
#if defined(TCP_ALLOW_TIMESTAMPS)
				if ((0 != con->use_timestamps) && (0 != incoming_options.has_timestamp))
				{
					tcp_process_time_sample(con, tcp_timestamp_time() - incoming_options.timestamp_echo);
				}
#endif
				if (ack_no == con->our_seqno + 1)
				{
					con->our_seqno += 1;
					con->their_seqno = seq_no + 1;
					con->retransmit_count = 0;

					if ((0 == con->use_timestamps) && (0 == con->retransmit_count))
					{
						tcp_process_time_sample(con, tcp_timestamp_time() - con->last_data_transmit_time_ms);
					}

					res = tcp_allocate_buffers(con);
					if (0 > res) // Failed to allocate buffers.
					{
#if defined(NETWORK_VERBOSE_ERROR)
					if (0 != (network_verbose & NETWORK_VERBOSE_ERROR))
					{
						PRINTF("Failed to allocate buffers for newly established connection %u\r\n",tcp_index_of_connection(con));
					}
#endif
						// Indicate that the problem was allocating resources.
						// It really should be in the socket() call, but since we allocate late,
						// it will be connect() that returns ENOMEM.
						con->resource_problem = 1;
						tcp_connection_signal_input(con); // Wake up the thread that has called connect().
						tcp_connection_signal_output(con);
						return tcp_make_reset_response(np, oh, tcph, payload_length);
					}
#if 0
					const char *hello = "Hello Connected World!\r\n";
					tcp_buffer_outgoing_data(con, hello, strlen(hello));
#endif
					con->their_window_size = ntohs(tcph->window_size); /** TODO Check if we need to consider scaling. **/
					tcp_change_state(con, TCP_STATE_ESTABLISHED);
					con->out_flags = TCP_FLAG_ACK;
					tcp_connection_signal_input(con); // Wake up the thread that has called connect().
					tcp_connection_signal_output(con);
					con->out_flags = TCP_FLAG_ACK;

#if defined(TCP_ALLOW_TIMESTAMPS)
					if (incoming_options.has_timestamp)
					{
						con->use_timestamps = 1;
						con->their_timestamp = incoming_options.timestamp;
					}
					else
					{
						con->use_timestamps = 0;
					}
#endif
					tcp_adjust_mss(con, &incoming_options);
					return create_ack_header(con, oh);
				}
				else
				{
					return tcp_make_reset_response(np, oh, tcph, payload_length);
				}
			}
			else
			{
				con->their_seqno += 1;
				tcp_change_state(con, TCP_STATE_SYN_RECEIVED);
#if defined(NETWORK_VERBOSE_TCP_STATE)
				if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
				{
					print_ip_address(con->connection_details.our_ip, "Our");
					print_ip_address(con->connection_details.peer_ip, "Peer");
					PRINTF("Our Port: %u, Peer Port: %u\r\n", con->connection_details.our_port, con->connection_details.peer_port);
				}
#endif
				con->their_window_size = ntohs(tcph->window_size); /** TODO Check if we need to consider scaling. **/

#if defined(TCP_ALLOW_TIMESTAMPS)
				if (incoming_options.has_timestamp)
				{
					con->use_timestamps = 1;
					con->their_timestamp = incoming_options.timestamp;
				}
				else
				{
					con->use_timestamps = 0;
				}
#endif
				tcp_adjust_mss(con, &incoming_options);
				return create_sync_header(con, oh, TCP_FLAG_SYN|TCP_FLAG_ACK, con->mss);
			}
		}
		return tcp_make_reset_response(np, oh, tcph, payload_length);
		break;

	case TCP_STATE_SYN_RECEIVED:
		if (flags & TCP_FLAG_SYN)
		{
			// We got another SYN while in the SYN_RECEIVED state.
			// We really need extra checks here /** TODO **/
			con->retransmit_timer_ms = con->rto_ms;
			con->timeout_timer_ms = TCP_CONNECTION_ESTABLISH_MS; // We do not want to wait forever in SYN_RECEIVED state.
			return create_sync_header(con, oh, TCP_FLAG_SYN|TCP_FLAG_ACK, con->mss);
		}


		if (flags & TCP_FLAG_ACK)
		{
			if (seq_no == con->their_seqno)
			{
				res = tcp_allocate_buffers(con);
				con->our_seqno += 1;
				con->retransmit_count = 0;
				if (0 > res) // Failed to allocate buffers.
				{
#if defined(NETWORK_VERBOSE_ERROR)
					if (0 != (network_verbose & NETWORK_VERBOSE_ERROR))
					{
						PRINTF("Failed to allocate buffers for newly established connection %u\r\n",tcp_index_of_connection(con));
					}
#endif
					// res = tcp_conditionally_make_reset(np, tcph, length, oh);
					tcp_cleanup_connection_structure(con);
					return tcp_make_reset_response(np, oh, tcph, payload_length);
				}
#if 0
				const char *hello = "Hello World!\r\n";
				tcp_buffer_outgoing_data(con, hello, strlen(hello));
#endif
				tcp_change_state(con, TCP_STATE_ESTABLISHED);
				con->out_flags = TCP_FLAG_ACK;
				lock_tcp();
				con->order = ++TCP_Globals.order;
				unlock_tcp();
				con->retransmit_timer_ms = con->rto_ms;
				con->their_window_size = ntohs(tcph->window_size); /** TODO Check if we need to consider scaling. **/
				tcp_adjust_mss(con, &incoming_options);
				if (con->incoming)
				{
					con->newly_established = 1;
					tcp_connection_t *c = find_listening_tcp_connection(con->connection_details.our_port);
#if defined(NETWORK_VERBOSE_TCP_INTERACTION)
					if (0 != (network_verbose & NETWORK_VERBOSE_TCP_INTERACTION))
					{
						PRINTF("Listening socket: %p\r\n", c);
					}
#endif
					if (0 != c)
					{
#if defined(NETWORK_VERBOSE_TCP_INTERACTION)
						if (0 != (network_verbose & NETWORK_VERBOSE_TCP_INTERACTION))
						{
							PRINTF("Signaling listening socket %u\r\n", tcp_index_of_connection(c));
						}
#endif
						tcp_connection_signal_input(c);
						tcp_connection_signal_output(c);
					}
				}
				else
				{
					tcp_connection_signal_input(con);
					tcp_connection_signal_output(con);
				}
				return 0; // I Think.
			}
		}
		break;

	case TCP_STATE_ESTABLISHED:
		if (0 == (flags & TCP_FLAG_ACK))
		{
			// In theory it should never happen, after the first SYN all packets should have ACK set.
			return -1;
		}
#if defined(TCP_ALLOW_TIMESTAMPS)
		if ((0 != con->use_timestamps) && (0 != incoming_options.has_timestamp))
		{
			tcp_process_time_sample(con, tcp_timestamp_time() - incoming_options.timestamp_echo);
		}
#endif
		con->out_flags = TCP_FLAG_ACK;

		// PRINTF("seq_no = 0x%08x, their_seqno=0x%08x\r\n", seq_no, con->their_seqno);
		if (seq_no == con->their_seqno) // Is this the right segment?
		{
			con->their_window_size = ntohs(tcph->window_size); /** TODO Check if we need to consider scaling. **/

			// Adjust where our transmitter is.
			ack_len = ack_no - con->our_seqno;
			if ((ack_len > 0) && (ack_len <= con->output_bytes_in_buffer + 1))
			{
				if ((0 == con->use_timestamps) && (0 == con->retransmit_count))
				{
					tcp_process_time_sample(con, tcp_timestamp_time() - con->last_data_transmit_time_ms);
				}

				if (ack_len != tcp_consume_outgoing_data(con, ack_len))
				{
#if defined(NETWORK_VERBOSE_TCP_OUTPUT)
					if (0 != (network_verbose & NETWORK_VERBOSE_TCP_OUTPUT))
					{
						PRINTF("TCP: Something has gone seriously wrong ACK: %u, ack_len = %u\r\n");
					}
#endif
				}
				con->our_seqno = ack_no;


				if (0 < ack_len)
				{
					con->retransmit_count = 0;
					tcp_connection_signal_output(con);
				}
			}

#if defined(NETWORK_VERBOSE_TCP_INPUT)
			if (0 != (network_verbose & NETWORK_VERBOSE_TCP_INPUT))
			{
				PUTS("TCP Incoming data.\r\n");
				HEXDUMP(payload, payload_length);
			}
#endif
			res = tcp_buffer_incoming_data(con, payload, payload_length);

#if defined(NETWORK_VERBOSE_TCP_INPUT)
			if (0 != (network_verbose & NETWORK_VERBOSE_TCP_INPUT))
			{
				PRINTF("payload_length = %u res = %u\r\n", payload_length, res);
			}
#endif
			if (res < payload_length)
			{
				PRINTF("TCP Input: Only %u bytes were buffered out of %u.\r\n", res, payload_length);
			}

			con->their_seqno += res;
			con->out_flags = TCP_FLAG_ACK;
			if (0 < res)
			{
				tcp_connection_signal_input(con);
			}

			if (0 != (flags & TCP_FLAG_FIN))
			{
				con->their_seqno++;
				tcp_change_state(con, TCP_STATE_CLOSE_WAIT);
				tcp_connection_signal_input(con); // Wake up anything that is reading or writing.
				tcp_connection_signal_output(con);
			}

#if defined(NETWORK_VERBOSE_TCP_OUTPUT)
			if (0 != (network_verbose & NETWORK_VERBOSE_TCP_OUTPUT))
			{
				PRINTF("con->output_bytes_in_buffer = %u\r\n", con->output_bytes_in_buffer);
			}
#endif

			//if ((0 != payload_length) || (0 != (flags & TCP_FLAG_FIN))) // We have received either some data or a FIN.
			//{
				if (0 == con->output_bytes_in_buffer)
				{
					if ((0 != payload_length) || (0 != (flags & TCP_FLAG_FIN)))
					{
						// If we have nothing to send, just send an ACK.
						return create_ack_header(con, oh);
					}
				}
				else
				{
					// Send an ACK with a chunk of data.
					// It may retransmit something early -- ignore that for now.
					if (con->last_seqno == con->our_seqno)
					{
						con->retransmit_count++;
						tcp_back_off_rto(con);
					}
					else
					{
						con->retransmit_count = 0;
					}
					con->retransmit_timer_ms = con->rto_ms;
					return tcp_prepare_buffer(con, output);
				}
			//}
		}
		else
		{
			// The seq number wasn't what we have expected.
			// Tell the peer where we are.
			return create_ack_header(con, oh);
		}
		break;

	case TCP_STATE_FIN_WAIT1:
		if (0 == (flags & TCP_FLAG_ACK))
		{
					// In theory it should never happen, after the first SYN all packets should have ACK set.
					return -1;
		}

		if ((seq_no == con->their_seqno) && (ack_no == con->our_seqno + 1))
		{
			if (!con->user_close)
			{
				res = tcp_buffer_incoming_data(con, payload, payload_length);
				con->their_seqno += res;
				if (0 < res)
				{
					tcp_connection_signal_input(con);
				}
			}
			else
			{
				res = 0;
			}

			if (0 == (flags & TCP_FLAG_FIN))
			{
				tcp_change_state(con, TCP_STATE_FIN_WAIT2);
				con->timeout_timer_ms = 2 * TCP_MSL; // We don't want to be stuck in FIN_WAIT2 forever, so set a time out.
				if (0 < res)
				{
					return create_ack_header(con, oh);
				}
				return 0;
			}
			else
			{
				tcp_change_state(con, TCP_STATE_CLOSING);
				con->out_flags = TCP_FLAG_ACK | TCP_FLAG_FIN;
				con->retransmit_timer_ms = con->rto_ms;
				con->timeout_timer_ms = 2 * TCP_MSL; // We don't want to be stuck in CLOSING forever, so set a time out.
				return create_ack_header(con, oh);
			}
		}

		if (con->user_close)
		{
			return tcp_make_reset_response(np, oh, tcph, payload_length); // We don't really care, our side of the socket is closed.
		}
		break;

	case TCP_STATE_FIN_WAIT2:
		if (0 == (flags & TCP_FLAG_ACK))
		{
			// In theory it should never happen, after the first SYN all packets should have ACK set.
			return -1;
		}

		if ((seq_no == con->their_seqno) && (ack_no == con->our_seqno + 1))
		{
			con->timeout_timer_ms = 2 * TCP_MSL;
			if (!con->user_close)
			{
				res = tcp_buffer_incoming_data(con, payload, payload_length);
				con->their_seqno += res;
				if (0 < res)
				{
					tcp_connection_signal_input(con);
				}
			}
			else
			{
				res = 0;
			}

			if (0 != (flags & TCP_FLAG_FIN))
			{
				con->our_seqno += 1;
				con->retransmit_count = 0;
				con->their_seqno += 1;
				tcp_change_state(con, TCP_STATE_TIME_WAIT);
				con->timeout_timer_ms = 2 * TCP_MSL;
				con->out_flags = TCP_FLAG_ACK;
				return create_ack_header(con, oh);
			}
			else
			{
				if (0 < res)
				{
					return create_ack_header(con, oh);
				}
			}
		}

		if (con->user_close)
		{
			return tcp_make_reset_response(np, oh, tcph, payload_length); // We don't really care, our side of the socket is closed.
		}
		break;

	case TCP_STATE_CLOSING:
		if (0 == (flags & TCP_FLAG_ACK))
		{
			// In theory it should never happen, after the first SYN all packets should have ACK set.
			return -1;
		}

		//print_tcp_segment_header(tcph, "CLOSING");
		//PRINTF("seq_no = %u their_seqno = %u ack_no = %u our_seqno = %u\r\n", seq_no, con->their_seqno, ack_no, con->our_seqno);
		if ((seq_no == con->their_seqno) && (ack_no == con->our_seqno + 1))
		{
			tcp_change_state(con, TCP_STATE_TIME_WAIT);
			con->timeout_timer_ms = 2 * TCP_MSL;
			return 0;
		}

		if (con->user_close)
		{
			return tcp_make_reset_response(np, oh, tcph, payload_length); // We don't really care, our side of the socket is closed.
		}
		break;

	case TCP_STATE_LASTACK:
		if (0 == (flags & TCP_FLAG_ACK))
		{
			// In theory it should never happen, after the first SYN all packets should have ACK set.
			return -1;
		}

		if ((seq_no == con->their_seqno) && (ack_no == con->our_seqno + 1))
		{
			if (!con->user_close) // If the socket was shut down, but the user did not call socket_close().
			{
				tcp_change_state(con, TCP_STATE_CLOSED);
				tcp_connection_signal_input(con);
				tcp_connection_signal_output(con);
				return 0;
			}
#if defined(NETWORK_VERBOSE_TCP_STATE)
			if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
			{
				PRINTF("TCP: Last Acknowledgment has been received, recycling connection structure [%u].\r\n", tcp_index_of_connection(con));
			}
#endif
			tcp_cleanup_connection_structure(con); // Clean up. We are going to TCP_STATE_CLOSED here.
			return 0;
		}

		if (flags == TCP_FLAG_FIN) // Check this! /** TODO **/
		{
			con->their_seqno++;
			con->out_flags = TCP_FLAG_FIN | TCP_FLAG_ACK;
			return create_tcp_segment_header(np, oh, 0, con->out_flags, tcp_get_window_size(con), con->our_seqno, con->their_seqno);
		}
		return tcp_make_reset_response(np, oh, tcph, payload_length); // We don't really care, our side of the socket is closed.
		break;

	case TCP_STATE_TIME_WAIT:
		if (0 == (flags & TCP_FLAG_ACK))
		{
			// In theory it should never happen, after the first SYN all packets should have ACK set.
			return -1;
		}

		if (0 == (flags & TCP_FLAG_FIN))
		{
			con->timeout_timer_ms = 2 * TCP_MSL;
			return 0;
		}
		break;

	case TCP_STATE_CLOSE_WAIT:
		if (0 == (flags & TCP_FLAG_ACK))
		{
			// In theory it should never happen, after the first SYN all packets should have ACK set.
			return -1;
		}
#if defined(TCP_ALLOW_TIMESTAMPS)
		if ((0 != con->use_timestamps) && (0 != incoming_options.has_timestamp))
		{
			tcp_process_time_sample(con, tcp_timestamp_time() - incoming_options.timestamp_echo);
		}
#endif
		if (seq_no == con->their_seqno) // Is this the right segment?
		{
			con->their_window_size = ntohs(tcph->window_size); /** TODO Check if we need to consider scaling. **/

			// Adjust where our transmitter is.
			ack_len = ack_no - con->our_seqno;
			if ((ack_len > 0) && (ack_len <= con->output_bytes_in_buffer + 1))
			{
				if (ack_len != tcp_consume_outgoing_data(con, ack_len))
				{
#if defined(NETWORK_VERBOSE_ERROR)
					if (0 != (network_verbose & NETWORK_VERBOSE_ERROR))
					{
						PRINTF("TCP: Something has gone seriously wrong ACK: %u, ack_len = %u\r\n");
					}
#endif
				}
				con->our_seqno = ack_no;
				if ((0 == con->use_timestamps) && (0 == con->retransmit_count))
				{
					tcp_process_time_sample(con, tcp_timestamp_time() - con->last_data_transmit_time_ms);
				}

				if (0 < ack_len)
				{
					con->retransmit_count = 0;
					tcp_connection_signal_output(con);
				}
			}

			if (0 == con->output_bytes_in_buffer)
			{
				if (0 != payload_length)
				{
					// This should never happen, the other side has closed its transmitter.
#if 0
					// If we have nothing to send, just send an ACK.
					con->out_flags = TCP_FLAG_ACK;
					return create_ack_header(con, oh);
#endif
#if defined(NETWORK_VERBOSE)
					if (0 != (network_verbose & (NETWORK_VERBOSE_TCP_TRAFFIC|NETWORK_VERBOSE_TCP_STATE | NETWORK_VERBOSE_TCP_RESET)))
					{
						PRINTF("TCP: Received data segment in CLOSE_WAIT [%u], resetting connetion.\r\n", tcp_index_of_connection(con));
					}
#endif
					return tcp_make_reset_response(np, oh, tcph, payload_length);
				}
				return 0;
			}
			else
			{
				// Send an ACK with a chunk of data.
				// It may retransmit something early -- ignore that for now.
				if (con->last_seqno == con->our_seqno)
				{
					con->retransmit_count++;
					tcp_back_off_rto(con);
				}
				else
				{
					con->retransmit_count = 0;
				}
				con->retransmit_timer_ms = con->rto_ms;
				return tcp_prepare_buffer(con, output);
			}
		}
		else
		{
			// The seq number wasn't what we have expected.
			// Tell the peer where we are.
			return create_ack_header(con, oh);
		}
		break;
	}

	return -1;
}

int process_tcp(network_packet_info_t *np, tcp_segment_header_t *tcph, int length, uint8_t *output, int output_length)
{
	int len;
	uint16_t data_offset = (ntohs(tcph->flags) & TCP_FLAG_DO_MASK) >> TCP_FLAG_DO_SHIFT;
	tcp_connection_t *con;
	np->peer_port = ntohs(tcph->source_port);
	np->our_port = ntohs(tcph->destination_port);

	NetStats.tcp_rx++;

#if defined(NETWORK_VERBOSE_TCP_TRAFFIC)
	if (0 != (network_verbose & NETWORK_VERBOSE_TCP_TRAFFIC))
	{
		print_tcp_segment_header(tcph, "Incoming");
		PRINTF("np->payload_offset = %u, output_length = %u\r\n",np->payload_offset, output_length);
	}
#endif

	con = find_tcp_connection(np, ntohs(tcph->flags));
	// con = 0; // For testing.
	if (0 == con)
	{
#if defined(NETWORK_VERBOSE_TCP_STATE)
		if (0 != (network_verbose & NETWORK_VERBOSE_TCP_STATE))
		{
			PUTS("TCP: Incoming packet was sent to an non-existent socket:\r\n");
			print_tcp_segment_header(tcph, "Incoming");
			print_ip_address(np->peer_ip, "Peer");
			PUTS("------------\r\n");
			print_all_low_level_headers(np->net, np->buffer);
			// HEXDUMP(tcph, length);
			//PRINTF("There does not seem to be an open connection or port %u.\r\n", np->our_port);
		}
#endif
		return tcp_make_reset_response(np, (tcp_segment_header_t *)output, tcph, length - (4 * data_offset));
	}

	tcp_lock_connection(con);
	// Keep track of this, in case we need to figure out if the peer has disappeared.
	con->last_input = OS_SYS_TICKS_TO_SECONDS(OS_SYS_GET_TIME_TICKS());
	len = process_tcp_packet(con, np, tcph, length, output, output_length);
	tcp_unlock_connection(con);
	if (len > 0)
	{
		NetStats.tcp_tx++;
	}
	return len;
}
// ------------------------------------------------
int tcp_init(void)
{
	int res, res1;
#if defined(NETWORK_VERBOSE)
	//network_verbose |= NETWORK_VERBOSE_TCP_TRAFFIC;
	// network_verbose |=  NETWORK_VERBOSE_TCP_STATE | NETWORK_VERBOSE_TCP_RESET | NETWORK_VERBOSE_TCP_RETRANSMISSION;
	// network_verbose |=  NETWORK_VERBOSE_TCP_STATE | NETWORK_VERBOSE_TCP_RESET;
	network_verbose |=  NETWORK_VERBOSE_TCP_RESET;
#endif
	res = tcp_data_init();
	res1 = tcp_periodic_init();
	return ((0 == res) && (0 == res1)) ? 0 : -1;
}
#endif

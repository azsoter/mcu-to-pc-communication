/*
* tcp_data.c
*
*  Created on: Nov 15, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2023.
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

#include <tcp.h>
#include <tcp_internals.h>
#include <string.h>
#include <printing.h>
#include <os_sys.h>

#if defined(NETWORK_TCP_SUPPORTED)
//
// Most of the stuff in this file will not scale well for hundreds or thousands of TCP connections.
// On the other hand if you need thousands of TCP connection you probably will need something more heavy duty than this network stack.
//

// TCP global variables.
tcp_globals_t TCP_Globals;

tcp_connection_t tcp_connections[MAX_NUMBER_OF_TCP_CONNECTIONS];

OS_SYS_Semaphore tcp_connection_locks[MAX_NUMBER_OF_TCP_CONNECTIONS];
OS_SYS_Semaphore tcp_connection_input_events[MAX_NUMBER_OF_TCP_CONNECTIONS];
OS_SYS_Semaphore tcp_connection_output_events[MAX_NUMBER_OF_TCP_CONNECTIONS];

// -----------------------------------------------------------------------------------------------------
void lock_tcp(void)
{
	OS_SYS_GETSEMAPHORE(TCP_Globals.tcp_lock, OS_SYS_TIMEOUT_FOREVER);
}

void unlock_tcp(void)
{
	OS_SYS_POSTSEMAPHORE(TCP_Globals.tcp_lock);
}

int tcp_index_of_connection(const tcp_connection_t *con)
{
	return con - tcp_connections;
}

void tcp_lock_connection(tcp_connection_t *con)
{
	int index = tcp_index_of_connection(con);
	// PRINTF("tcp_lock_connection(%u)\r\n", index);
	// PRINTF("%2u: tcp_lock_connection(%u)\r\n", RTOS_GetCurrentTask()->Priority, index);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_TCP_CONNECTIONS > index));
	OS_SYS_GETSEMAPHORE(tcp_connection_locks[index], OS_SYS_TIMEOUT_FOREVER);
}

void tcp_unlock_connection(tcp_connection_t *con)
{
	int index = tcp_index_of_connection(con);
	// PRINTF("tcp_unlock_connection(%u)\r\n", index);
	// PRINTF("%2u: tcp_unlock_connection(%u)\r\n", RTOS_GetCurrentTask()->Priority, index);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_TCP_CONNECTIONS > index));
	OS_SYS_POSTSEMAPHORE(tcp_connection_locks[index]);
}
// -------------------------------------------------------
void tcp_connection_signal_input(tcp_connection_t *con)
{
	int index = tcp_index_of_connection(con);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_TCP_CONNECTIONS > index));
	OS_SYS_POSTSEMAPHORE(tcp_connection_input_events[index]);
#if defined(NETWORK_SOCKET_SELECT_SUPPORTED)
	tcp_signal_multi_socket_monitoring(con->wait_handle, con, 1);
#endif
}

int tcp_connection_wait_input(tcp_connection_t *con, OS_SYS_Time time_out)
{
	int index = tcp_index_of_connection(con);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_TCP_CONNECTIONS > index));
	return OS_SYS_GETSEMAPHORE(tcp_connection_input_events[index], time_out);
}

void tcp_connection_signal_output(tcp_connection_t *con)
{
	int index = tcp_index_of_connection(con);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_TCP_CONNECTIONS > index));
	OS_SYS_POSTSEMAPHORE(tcp_connection_output_events[index]);
#if defined(NETWORK_SOCKET_SELECT_SUPPORTED)
	tcp_signal_multi_socket_monitoring(con->wait_handle, con, 0);
#endif
}

int tcp_connection_wait_output(tcp_connection_t *con, OS_SYS_Time time_out)
{
	int index = tcp_index_of_connection(con);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_TCP_CONNECTIONS > index));
	return OS_SYS_GETSEMAPHORE(tcp_connection_output_events[index], time_out);
}

void tcp_connection_reset_output(tcp_connection_t *con)
{
	int index = tcp_index_of_connection(con);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_TCP_CONNECTIONS > index));
	OS_SYS_RESETSEMAPHORE(tcp_connection_output_events[index]);
}
// -------------------------------------------------------
int tcp_connection_wait_incoming(tcp_connection_t *con, OS_SYS_Time time_out)
{
	int index = tcp_index_of_connection(con);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_TCP_CONNECTIONS > index));
	OS_SYS_RESETSEMAPHORE(tcp_connection_input_events[index]);
	if (0 == con->input_bytes_in_buffer)
	{
		return OS_SYS_GETSEMAPHORE(tcp_connection_input_events[index], time_out);
	}
	return OS_SYS_RESULT_OK;
}

// Find the TCP connection that the peer is trying to talk to.
tcp_connection_t *find_tcp_connection(const network_packet_info_t *np, uint16_t flags)
{
	tcp_connection_t *con;
	uint16_t destination_port = np->our_port;
    int i;
    for (i = 0; i < MAX_NUMBER_OF_TCP_CONNECTIONS; i++)
    {
    	con = &tcp_connections[i];

#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_TCP_INTERACTION))
		{
			PRINTF("%s, con[%u]: state = %u, protocol = %u, our port = %u, looking for port = %u, peer port = %u\r\n", __FUNCTION__, i, con->state, con->connection_details.protocol, con->connection_details.our_port, destination_port, con->connection_details.peer_port);
			print_ip_address(np->peer_ip, "Peer (np)");
			print_ip_address(con->connection_details.peer_ip, "Peer (con)");
		}
#endif

    	if (!con->in_use)
    	{
    	    continue;
    	}

    	if (IP_PROTOCOL_TCP != con->connection_details.protocol)
    	{
    		continue;
    	}

    	if (con->connection_details.our_port != destination_port)
    	{
    		continue;
    	}

    	if (IP_EQ(con->connection_details.peer_ip, np->peer_ip) && (con->connection_details.peer_port == np->peer_port))
    	{
    		return con;
    	}

    	if (IP_EQ(IP_ADDRESS_ZERO, con->connection_details.peer_ip) && (0 == con->connection_details.peer_port))
    	{
    		//if ((TCP_STATE_LISTEN == con->state) || (TCP_STATE_SYN_RECEIVED == con->state))
    		if (TCP_STATE_LISTEN == con->state)
    		{
    			if (TCP_FLAG_SYN == (flags & (TCP_FLAG_SYN|TCP_FLAG_ACK|TCP_FLAG_RST)))
    			{
    				return con;
    			}
    		}
    	}
    }
    return 0;
}

tcp_connection_t *find_listening_tcp_connection(uint16_t port)
{
	int i;
	tcp_connection_t *con;

	for (i = 0; i < MAX_NUMBER_OF_TCP_CONNECTIONS; i++)
	{
		con = &tcp_connections[i];
#if defined(NETWORK_VERBOSE_TCP_INTERACTION)
		if (0 != (network_verbose & NETWORK_VERBOSE_TCP_INTERACTION))
		{
			PRINTF("find_listening_tcp_connection(%d), con: state = %u, protocol = %u, port = %u\r\n", port, con->state, con->connection_details.protocol, con->connection_details.our_port);
		}
#endif
		if (IP_PROTOCOL_TCP != con->connection_details.protocol)
		{
			continue;
		}

		if ((TCP_STATE_LISTEN == con->state) && (port == con->connection_details.our_port))
		{
			return con;
		}
	}
	return 0;
}

// Just check for the existence of a newly established connection on a certain port.
// Return 1 on success and 0 if no such connection.
int tcp_check_if_incoming_connected(uint16_t port)
{
	int i;
		tcp_connection_t *con;
//		tcp_connection_t *ret = 0;

		for (i = 0; i < MAX_NUMBER_OF_TCP_CONNECTIONS; i++)
		{
			con = &tcp_connections[i];
			if (!con->in_use)
			{
				continue;
			}

			if ((IP_PROTOCOL_TCP == con->connection_details.protocol) && con->newly_established && (port == con->connection_details.our_port))
			{
				return 1;
			}
		}
		return 0;
}

// Find the oldest "newly established" connection.
// It returns the connection structure still locked.
tcp_connection_t *tcp_find_newly_established_connection(uint16_t port)
{
	int i;
	tcp_connection_t *con;
	tcp_connection_t *ret = 0;

	for (i = 0; i < MAX_NUMBER_OF_TCP_CONNECTIONS; i++)
	{
		con = &tcp_connections[i];
#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_TCP_INTERACTION))
		{
			PRINTF("tcp_find_newly_established_connection(%d), con: state = %u, protocol = %u, port = %u\r\n", port, con->state, con->connection_details.protocol, con->connection_details.our_port);
		}
#endif
		if ((IP_PROTOCOL_TCP == con->connection_details.protocol) && con->newly_established)
		{
			tcp_lock_connection(con);
			//if (con->newly_established && (TCP_STATE_ESTABLISHED == con->state) && (port == con->connection_details.our_port))
			// Do not check for being in the ESTABLISHED state.
			// If the other side closes very quickly we can be in CLOSE_WAIT before the socket is even accept()-ed.
			if (con->newly_established && (port == con->connection_details.our_port))
			{
				if (0 == ret) // This is the first one found that fits the criteria.
				{
					ret = con;
				}
				else
				{
					if (ret->order > con->order) // "Con" was established before "ret".
					{
						tcp_unlock_connection(ret);
						ret = con;
					}
					else
					{
						tcp_unlock_connection(con);
					}
				}
			}
			else
			{
				tcp_unlock_connection(con);
			}
		}
	}
	return ret;
}

void tcp_initialize_connection_structure(tcp_connection_t *con)
{
	int index = tcp_index_of_connection(con);
	OS_SYS_ASSERT((0 <= index) && (MAX_NUMBER_OF_TCP_CONNECTIONS > index));

	memset(con, 0, sizeof(tcp_connection_t));
	con->state = TCP_STATE_CLOSED;
	con->mss = TCP_DEFAULT_MSS;	// Default value of MSS, it may be negotiated during initial handshake.
	con->rto_ms = TCP_DEFAULT_RTO_MS;
#if defined(TCP_KEEPALIVE)
	con->keep_alive = 1;
	con->keepalive_idle = TCP_KEEPALIVE_DEFAULT_IDLE;
	con->keepalive_interval = TCP_KEEPALIVE_DEFAULT_INTERVAL;
	con->keepalive_retries = TCP_KEEPALIVE_DEFAULT_RETRIES;
#endif
	lock_tcp();
	con->our_seqno = TCP_Globals.tcp_iss + OS_SYS_GET_TIME_TICKS();
	TCP_Globals.tcp_iss += 64000;
	unlock_tcp();
	OS_SYS_RESETSEMAPHORE(tcp_connection_input_events[index]);
	OS_SYS_RESETSEMAPHORE(tcp_connection_output_events[index]);
}

// Find an unused connection and return it.
// Before returning mark it as used.
tcp_connection_t *grab_an_unused_tcp_connection(void)
{
	tcp_connection_t *con;
	tcp_connection_t *ret = 0;
	int i;

    for (i = 0; i < MAX_NUMBER_OF_TCP_CONNECTIONS; i++)
    {
    	con = &tcp_connections[i];
#if defined(NETWORK_VERBOSE_TCP_INTERACTION)
    	if (0 != (network_verbose & NETWORK_VERBOSE_TCP_INTERACTION))
    	{
    		PRINTF("con[%u] state = %u (%s) in_use = %u\r\n",i, con->state, tcp_get_state_name(con->state), con->in_use);
    	}
#endif
    	if (!con->in_use)
    	{
    		tcp_lock_connection(con);
    		if (!con->in_use)
    		{
    			ret = con;
    			tcp_cleanup_connection_structure(ret);
    			tcp_initialize_connection_structure(ret);
    			ret->in_use = 1; // This has to be last otherwise it gets wiped out.
    		}
    		tcp_unlock_connection(con);

    		if (0 != ret)
    		{
    			return ret;
    		}
    	}
    }
    return 0;
}

// Find a connection where our side uses a certain port number.
// Needed for socket_bind().
tcp_connection_t *tcp_find_port(uint16_t port)
{
	int i;
	tcp_connection_t *con;
	for (i = 0; i < MAX_NUMBER_OF_TCP_CONNECTIONS; i++)
	{
		con = &(tcp_connections[i]);
		if ((con->in_use) && (port == con->connection_details.our_port))
		{
			return con;
		}
	}
	return 0;
}
// ---------------------------------------------------------------------------------------------------------
int tcp_count_dependents(tcp_connection_t *con)
{
	uint16_t port;
	int count = 0;
	int i;
	tcp_connection_t *c;

	if (0 == con)
	{
		return 0;
	}

	port = con->connection_details.our_port;
	for (i = 0; i < MAX_NUMBER_OF_TCP_CONNECTIONS; i++)
	{
		c = &(tcp_connections[i]);
		if (c->in_use && c->incoming && (port == c->connection_details.our_port))
		{
			tcp_lock_connection(c);
				if (c->in_use && c->incoming && (port == c->connection_details.our_port)) // Re-check after locking.
				{
					count += 1;
				}
			tcp_unlock_connection(c);
		}
	}
	return count;
}

void tcp_cull_dependents(tcp_connection_t *con)
{
	uint16_t port;
	int i;
	tcp_connection_t *c;

	if (0 == con)
	{
		return;
	}

	port = con->connection_details.our_port;
	for (i = 0; i < MAX_NUMBER_OF_TCP_CONNECTIONS; i++)
	{
		c = &(tcp_connections[i]);
		if (c->in_use && c->incoming && (port == c->connection_details.our_port))
		{
			tcp_lock_connection(c);
				if (c->in_use && c->incoming && (port == c->connection_details.our_port)) // Re-check after locking.
				{
					tcp_terminate_connection_unexpectedly(c);

				}
			tcp_unlock_connection(c);
		}
	}
}
// ---------------------------------------------------------------------------------------------------------
int tcp_copy_data(uint8_t *to, const uint8_t *from, int space, int length)
{
	int cnt = (space <= length) ? space : length;
	memcpy(to, from, cnt);
	return cnt;
}
// ---------------------------------------------------------------------------------------------------------
int tcp_is_readable(const tcp_connection_t *con)
{
	if (!con->in_use)
	{
		return 0; // Not a valid connection / socket.
	}

	if (TCP_STATE_CLOSE_WAIT == con->state)
	{
		return 1; // If the other side has already closed a read() will succeed, but it may return EOF.
	}

	return (0 != con->input_bytes_in_buffer);
}


int tcp_data_init(void)
{
	int i;

	OS_SYS_CREATESEMAPHORE(TCP_Globals.tcp_lock, 1);
	// TCP_Globals.net = net;
	TCP_Globals.tcp_iss = 0xFFFF & NETWORK_RANDOM();
	TCP_Globals.order = 0;

	memset(tcp_connections, 0, sizeof(tcp_connections));
	for (i = 0; i < MAX_NUMBER_OF_TCP_CONNECTIONS; i++)
	{
		OS_SYS_CREATESEMAPHORE(tcp_connection_locks[i], 1);
		OS_SYS_CREATESEMAPHORE(tcp_connection_input_events[i], 0);
		OS_SYS_CREATESEMAPHORE(tcp_connection_output_events[i], 0);
	}
	tcp_buffers_init();
	return 0;
}
#endif

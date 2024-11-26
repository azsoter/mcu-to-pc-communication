/*
* socket.c
*
*  Created on: Nov 20, 2020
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

#include <network_config.h>
#include <network.h>

#if defined(NETWORK_TCP_SUPPORTED) || defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
#include <socket.h>
#if defined(NETWORK_TCP_SUPPORTED)
#include <tcp_internals.h>
#endif
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
#include <udp_api.h>
#endif
#include <printing.h>
#include <api_error.h>

#if defined(NETWORK_TCP_SUPPORTED) && defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
#if ((TCP_SOCKET_NUMBER_OFFSET) + (MAX_NUMBER_OF_TCP_CONNECTIONS)) > (UDP_SOCKET_NUMBER_OFFSET)
#error Configuration error: UDP_SOCKET_NUMBER_OFFSET cannot be smaller than MAX_NUMBER_OF_TCP_CONNECTIONS.
#endif
#endif

#include <string.h>

#undef DEBUG_BLOCKING_WRITE
#undef DEBUG_SOCKET_API_CALLS
// ---------------------------------------- Utility functions ----------------------------------------
uint16_t choose_ephemeral_port_number(void)
{
	uint16_t port = (0x3FFF & (NETWORK_RANDOM())) + 0xC000;
	return port;
}

#if defined(NETWORK_TCP_SUPPORTED)
int socket_is_tcp(int sd)
{
	return ((TCP_SOCKET_NUMBER_OFFSET <= sd) && ((TCP_SOCKET_NUMBER_OFFSET + MAX_NUMBER_OF_TCP_CONNECTIONS) > sd));
}

tcp_connection_t *socket_sd_to_tcp_structure(int sd)
{
	int ix;
	if (socket_is_tcp(sd)) // TCP Socket.
	{
		ix = sd - TCP_SOCKET_NUMBER_OFFSET;
		return &(tcp_connections[ix]);
	}
	return 0;
}

int tcp_assign_port(tcp_connection_t *con, uint16_t port)
{
	int res = -1;
	lock_tcp();
	if (0 == tcp_find_port(port))
	{
		con->connection_details.our_port = port;
		res = 0;
	}
	unlock_tcp();
	return res;
}
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
udp_socket_t *socket_sd_to_udp_structure(int sd)
{
	int ix;
	ix = sd - UDP_SOCKET_NUMBER_OFFSET;

	if ((0 <= ix) && (MAX_NUMBER_OF_UDP_SOCKETS > ix)) // UDP Socket.
	{
		return &(udp_sockets[ix]);
	}
	return 0;
}

int udp_assign_port(udp_socket_t *udps, uint16_t port)
{
	int res = -1;
	lock_udp();
	if (0 == udp_find_port(port))
	{
		udps->our_port = port;
		res = 0;
	}
	unlock_udp();
	return res;
}
#endif
// --------------------------------------- Interface functions ---------------------------------------
int socket(int domain, int type, int protocol)
{
#if defined(NETWORK_TCP_SUPPORTED)
	tcp_connection_t *con;
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udp_socket_t *udps;
#endif

#if !defined(NETWORK_IPV6_SUPPORTED)
	if (AF_INET6 == domain)
	{
		return API_EAFNOSUPPORT;
	}
#endif

#if 0 && !defined(NETWORK_IPV4_SUPPORTED)
	if (AF_INET == domain)
	{
		return API_EAFNOSUPPORT;
	}
#endif

	if ((AF_INET != domain) && (AF_INET6 != domain))
	{
		return API_EAFNOSUPPORT;
	}

#if defined(NETWORK_TCP_SUPPORTED)
	if (SOCK_STREAM == type)
	{
		con = grab_an_unused_tcp_connection();

		if (0 == con)
		{
			return API_ENFILE;
		}

		return TCP_SOCKET_NUMBER_OFFSET + tcp_index_of_connection(con);
	}
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	if (SOCK_DGRAM == type)
	{
		udps = grab_an_unused_udp_socket();

		if (0 == udps)
		{
			return API_ENFILE;
		}

		return UDP_SOCKET_NUMBER_OFFSET + udp_index_of_socket(udps); // UDP socket numbers are shifted.
	}
#endif

	return API_EINVAL;
}

int socket_bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen)
{
	int res = API_EINVAL;
	uint16_t port;
#if defined(NETWORK_TCP_SUPPORTED)
	tcp_connection_t *con;
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udp_socket_t *udps;
#endif

	struct sockaddr_in *address = (struct sockaddr_in *)addr;

	if (0 == addr)
	{
		return API_EINVAL;
	}

#if !defined(NETWORK_IPV6_SUPPORTED)
	if (AF_INET6 == addr->sa_family)
	{
		return API_EINVAL;
	}
#endif

#if !defined(NETWORK_IPV4_SUPPORTED)
	if (AF_INET == addr->sa_family)
	{
		return API_EINVAL;
	}
#endif

	if ((AF_INET != addr->sa_family) && (AF_INET6 != addr->sa_family))
	{
		return API_EINVAL;
	}

	if (0 > sockfd)
	{
		return API_EBADF;
	}

#if defined(NETWORK_TCP_SUPPORTED)
	con = socket_sd_to_tcp_structure(sockfd);
	if (0 != con) // TCP Socket.
	{
		tcp_lock_connection(con);
		if ((!con->in_use) || (TCP_STATE_CLOSED != con->state))
		{
#if defined(DEBUG_SOCKET_API_CALLS)
			PRINTF("STATE in_use=%u state=%u\r\n", con->in_use, con->state);
#endif
			res = API_EBADF;
		}
		else
		{
			con->connection_details.protocol = IP_PROTOCOL_TCP;
#if defined(NETWORK_IPV6_SUPPORTED)
			if (AF_INET6 == addr->sa_family)
			{
				con->connection_details.is_ipv6 = 1;
				con->connection_details.our_ip = address->sin6_addr.s6_addr;
			}
			else
			{
				con->connection_details.is_ipv6 = 0;
				SET_IPv4_Addr(con->connection_details.our_ip, ntohl(address->sin_addr.s_addr));
			}
#else
			con->connection_details.our_ip = ntohl(address->sin_addr.s_addr);
#endif
			port = ntohs(address->sin_port);
			if (INPORT_ANY == port)
			{
				 // We have so few sockets that this should always succeed in a few tries since only a few
				 // of the the possible numbers can be in use.
				while (0 != tcp_assign_port(con, choose_ephemeral_port_number()));
				res = 0;
			}
			else
			{
				if (0 == tcp_assign_port(con, port))
				{
					res = 0;
				}
				else
				{
					res = API_EADDRINUSE;
				}
			}
		}
		tcp_unlock_connection(con);
		return res;
	}
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udps = socket_sd_to_udp_structure(sockfd);

	if (0 != udps) // UDP Socket.
	{
		udp_lock_socket(udps);
		if (udps->in_use)
		{
#if defined(NETWORK_IPV6_SUPPORTED)
			if (AF_INET6 == addr->sa_family)
			{
				udps->is_ipv6 = 1;
				udps->our_ip_address = address->sin6_addr.s6_addr;
			}
			else
			{
				udps->is_ipv6 = 0;
				SET_IPv4_Addr(udps->our_ip_address, ntohl(address->sin_addr.s_addr));
			}
#else
			udps->our_ip_address = ntohl(address->sin_addr.s_addr);
#endif
			port = ntohs(address->sin_port);
			if (INPORT_ANY == port)
			{
				 // We have so few sockets that this should always succeed in a few tries since only a few
				 // of the the possible numbers can be in use.
				while (0 != udp_assign_port(udps, choose_ephemeral_port_number()));
				res = 0;
			}
			else
			{
				if (0 == udp_assign_port(udps, port))
				{
					res = 0;
				}
				else
				{
					res = API_EADDRINUSE;
				}
			}
		}
		else
		{
			res = API_EBADF;
		}
		udp_unlock_socket(udps);

		return res;
	}
#endif

	return API_EBADF;
}

int socket_close(int sockfd)
{
	int res;
#if defined(NETWORK_TCP_SUPPORTED)
	tcp_connection_t *con;
#endif


#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udp_socket_t *udps;
#endif

	if (0 > sockfd)
	{
		return API_EBADF;
	}

#if defined(NETWORK_TCP_SUPPORTED)
	con = socket_sd_to_tcp_structure(sockfd);

	if (0 != con) // A TCP socket.
	{
		if ((!con->in_use) || (con->user_close))
		{
			return API_EBADF;
		}

		return tcp_user_close(con);
	}
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udps = socket_sd_to_udp_structure(sockfd);
	if (0 != udps) // UDP socket.
	{
		udp_lock_socket(udps);
		if (udps->in_use)
		{
			udp_cleanup_socket_structure(udps);
			res = 0;
		}
		else
		{
			res = API_EBADF;
		}
		udp_unlock_socket(udps);

		return res;
	}
#endif

	return API_ENOTSOCK;
}

#if defined(NETWORK_TCP_SUPPORTED)
ssize_t write_tcp_socket_nonblocking(int sockfd, const void *buf, size_t count)
{
	int res;
	tcp_connection_t *con;

	if (0 > sockfd)
	{
		return API_EBADF;
	}

	con = socket_sd_to_tcp_structure(sockfd);

	if (0 == con)
	{
		return API_EBADF;
	}


	if ((!con->in_use) || (con->user_close))
	{
		return API_EBADF;
	}

	if (((TCP_STATE_ESTABLISHED != con->state) && (TCP_STATE_CLOSE_WAIT != con->state)) || con->shutdown_transmitter)
	{
		return 0; // EOF -- Not sure this is the correct value for writes.
	}

	res = tcp_user_write(con, buf, count);

	if (0 == res)
	{
		return API_EAGAIN;
	}

	return res;
}

ssize_t socket_write_nonblocking(int fd, const void *buf, size_t count)
{
	return write_tcp_socket_nonblocking(fd, buf, count);
}

ssize_t write_tcp_socket_blocking(int sockfd, const void *buf, size_t count)
{
	ssize_t remaining = count;
	ssize_t res;
	tcp_connection_t *con;

	if (0 > sockfd)
	{
		return API_EBADF;
	}

	con = socket_sd_to_tcp_structure(sockfd);

	if (0 == con)
	{
		return API_EBADF;
	}


	if ((!con->in_use) || (con->user_close))
	{
		return API_EBADF;
	}

	if (((TCP_STATE_ESTABLISHED != con->state) && (TCP_STATE_CLOSE_WAIT != con->state)) || con->shutdown_transmitter)
	{
		return 0; // EOF -- Not sure this is the correct value for writes.
	}

	while (0 < remaining)
	{
#if defined(DEBUG_BLOCKING_WRITE)
		PUTS("Writing....\r\n");
#endif
		res = tcp_user_write(con, buf, remaining);

#if defined(DEBUG_BLOCKING_WRITE)
		PRINTF("tcp_user_write() = %d\r\n", res);
#endif

		if (0 >= res)
		{
#if defined(DEBUG_BLOCKING_WRITE)
			PRINTF("state = %u\r\n", con->state);
#endif
			if (((TCP_STATE_ESTABLISHED != con->state) && (TCP_STATE_CLOSE_WAIT != con->state)) || con->shutdown_transmitter)
			{
				return count - remaining;
			}
		}

		if (0 < res)
		{
			remaining -= res;
			buf += res;
		}

		if (0 < remaining)
		{
#if defined(DEBUG_BLOCKING_WRITE)
			PUTS("Write Waiting.....\r\n");
#endif
			tcp_connection_wait_output(con, OS_SYS_TIMEOUT_FOREVER);
		}
	}

	return count;
}

ssize_t socket_write_blocking(int fd, const void *buf, size_t count)
{
	return write_tcp_socket_blocking(fd, buf, count);
}

// Making sure that all data has been sent and actually acknowledged by the peer.
// This is a blocking call, it only returns when the data has already been delivered or
// there is some error condition.
// It does NOT help delivering the data any faster, its only purpose is if the application code needs to know
// that the data written to a TCP socket has already been delivered to peer.
int socket_flush(int sockfd)
{
	tcp_connection_t *con;

	if (0 > sockfd)
	{
		return API_EBADF;
	}

	con = socket_sd_to_tcp_structure(sockfd);

	if (0 == con)
	{
		return API_EBADF;
	}

	if ((!con->in_use) || (con->user_close))
	{
		return API_EBADF;
	}

	while (0 != con->output_bytes_in_buffer)
	{
		if ((TCP_STATE_ESTABLISHED == con->state) || (TCP_STATE_CLOSE_WAIT == con->state))
		{
			tcp_connection_wait_output(con, OS_SYS_TIMEOUT_FOREVER);
		}
		else
		{
			return API_ENOTCONN; // No connection (at least it is not actually writable).
		}
	}

	return 0;
}

// A non-blocking version of socket_flush() that checks if there all the data has been flushed.
// It returns 0 on success and API_EAGAIN if the flush would block.
int socket_check_flushed(int sockfd)
{
	tcp_connection_t *con;

	if (0 > sockfd)
	{
		return API_EBADF;
	}

	con = socket_sd_to_tcp_structure(sockfd);

	if (0 == con)
	{
		return API_EBADF;
	}

	if ((!con->in_use) || (con->user_close))
	{
		return API_EBADF;
	}

	if (0 != con->output_bytes_in_buffer)
	{
		if ((TCP_STATE_ESTABLISHED == con->state) || (TCP_STATE_CLOSE_WAIT == con->state))
		{
			return API_EAGAIN;
		}
		else
		{
			return API_ENOTCONN; // No connection (at least it is not actually writable).
		}
	}

	return 0;
}

ssize_t read_tcp_socket_nonblocking(int sockfd, void *buf, size_t count)
{
	int res;
	tcp_connection_t *con;

	if (0 > sockfd)
	{
		return API_EBADF;
	}

	con = socket_sd_to_tcp_structure(sockfd);

	if (0 == con)
	{
		return API_EBADF;
	}

	if ((!con->in_use) || (con->user_close))
	{
		return API_EBADF;
	}

	if (0 == con->input_bytes_in_buffer)
	{
		if ((TCP_STATE_ESTABLISHED != con->state) && (TCP_STATE_FIN_WAIT1 != con->state)  && (TCP_STATE_FIN_WAIT2 != con->state))
		{
			return 0; // EOF
		}
	}

	res = tcp_user_read(con, buf, count);

	if (res < 0)
	{
		// Socket may be closed or never connected? /** TODO Check this further. **/
		return 0;
	}

	if (0 == res)
	{
		// PRINTF("read_tcp_socket() state = %u, bytes in the buffer = %u all received = %u\r\n", con->state, con->input_bytes_in_buffer, con->statistics_all_received);
		return API_EAGAIN;
	}

	return res;
}

ssize_t socket_read_nonblocking(int fd, void *buf, size_t count)
{
	return read_tcp_socket_nonblocking(fd, buf, count);
}

#undef DEBUG_BLOCKING_READ
ssize_t read_tcp_socket_blocking(int sockfd, void *buf, size_t count)
{
	ssize_t res;
	tcp_connection_t *con;

	if (0 > sockfd)
	{
		return API_EBADF;
	}

	con = socket_sd_to_tcp_structure(sockfd);

	if (0 == con)
	{
		return API_EBADF;
	}

	if (!con->in_use)
	{
		return API_EBADF;
	}

	while (1)
	{
		if (0 == con->input_bytes_in_buffer)
		{
#if defined(DEBUG_BLOCKING_READ)
			PRINTF("state = %u\r\n", con->state);
#endif
			if ((TCP_STATE_ESTABLISHED != con->state) && (TCP_STATE_FIN_WAIT1 != con->state)  && (TCP_STATE_FIN_WAIT2 != con->state))
			{
				return 0; // EOF.
			}
#if defined(DEBUG_BLOCKING_READ)
			PUTS("Read Waiting.....\r\n");
#endif
			tcp_connection_wait_input(con, OS_SYS_TIMEOUT_FOREVER);
		}

#if defined(DEBUG_BLOCKING_READ)
		PUTS("Reading....\r\n");
#endif
		res = tcp_user_read(con, buf, count);
#if defined(DEBUG_BLOCKING_READ)
		PRINTF("tcp_user_read() = %d\r\n", res);
#endif
		if (0 < res)
		{
			// Read some data, so return it.
			return res;
		}
	}
}

// It is not the same as a readn(), i.e. it does not guarantee how many bytes will be read.
// It will wait until something comes in, or the socket is closed or has an error before returning.
// It is more efficient to block here than repeatedly calling the non-blocking version from user code.
ssize_t socket_read_blocking(int fd, void *buf, size_t count)
{
	return read_tcp_socket_blocking(fd, buf, count);
}


// A readn() function that does not just block but repeatedly tries to read until the entire buffer is read
// or there is an EOF (other size closed the connection) or there is an error.
ssize_t socket_readen_blocking(int fd, void *buf, size_t count)
{
	ssize_t read_cnt = 0;
	unsigned char *p = (unsigned char *)buf;
	ssize_t cnt;

	while (read_cnt < count)
	{
		cnt = read_tcp_socket_blocking(fd, p + read_cnt, count - read_cnt);
		if (0 >= cnt)
		{
			if (0 != read_cnt)
			{
				return read_cnt;
			}
			else
			{
				return cnt;
			}
		}
		read_cnt += cnt;
	}

	return read_cnt;
}

int socket_listen(int sockfd, int backlog)
{
	int res;
	tcp_connection_t *con;

	if (0 > sockfd)
	{
		return API_EBADF;
	}

	con = socket_sd_to_tcp_structure(sockfd);

	if (0 == con)
	{
		return API_EBADF;
	}

	if (0 != find_listening_tcp_connection(con->connection_details.our_port))
	{
		// Another socket is already listening on the port.
		return API_EADDRINUSE;
	}

	tcp_lock_connection(con);
	if ((!con->in_use) || (TCP_STATE_CLOSED != con->state))
	{
		res = API_EBADF;
	}
	else
	{
		backlog = (backlog < 1) ? 1 : backlog;
		backlog = (backlog >= MAX_NUMBER_OF_TCP_CONNECTIONS) ? (MAX_NUMBER_OF_TCP_CONNECTIONS - 1) : backlog;
		con->backlog = backlog;
		tcp_change_state(con, TCP_STATE_LISTEN);
		res = 0;
	}
	tcp_unlock_connection(con);

	return res;
}

// An implementation of accept()
// The flags argument may have MSG_DONTWAIT set to make the call non-blocking.
int socket_accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen, int flags)
{
	tcp_connection_t *con;
	tcp_connection_t *c;
	struct sockaddr_in *address = (struct sockaddr_in *)addr;
	uint16_t port;

	if (0 > sockfd)
	{
		return API_EBADF;
	}

	con = socket_sd_to_tcp_structure(sockfd);

	if (0 == con)
	{
		return API_EBADF;
	}

	port = con->connection_details.our_port;

	while (TCP_STATE_LISTEN == con->state)
	{
		if (0 == (MSG_DONTWAIT & flags)) // Blocking call.
		{
			// Newly established connection means that the socket becomes writable.
			tcp_connection_wait_output(con, RTOS_TIMEOUT_FOREVER); /** TODO This may have to be some reasonable long time, not forever. **/
		}

		c = tcp_find_newly_established_connection(port); // This returns the connection structure already locked.

		if (0 != c)
		{
#if defined(DEBUG_SOCKET_API_CALLS)
			PRINTF("ACCEPT connection = %p\r\n", c);
#endif
			c->newly_established = 0;
			c->incoming = 0; // Socket is being accept()-ed, it not longer matters after this which side has connected.
			if (0 != addr)
			{
				address->sin_port = htons(c->connection_details.peer_port);
#if defined(NETWORK_IPV6_SUPPORTED)
				address->sin_family = (c->connection_details.is_ipv6) ? AF_INET6 : AF_INET;
				address->sin6_addr.s6_addr = c->connection_details.peer_ip;
#else
				address->sin_family = AF_INET;
				address->sin_addr.s_addr = htonl(c->connection_details.peer_ip);
#endif

				*addrlen = sizeof(struct sockaddr_in);
			}
			tcp_unlock_connection(c);
			return TCP_SOCKET_NUMBER_OFFSET + tcp_index_of_connection(c);
		}

		if (0 != (MSG_DONTWAIT & flags)) // Non-blocking call.
		{
			return API_EAGAIN;
		}
	}

	return API_EINVAL;
}

// The flags argument may have MSG_DONTWAIT set to make the call non-blocking.
int tcp_connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen, int flags)
{
	int res;
	tcp_connection_t *con;
	struct sockaddr_in *in_addr = (struct sockaddr_in *)addr;
#if defined(NETWORK_IPV6_SUPPORTED)
	ip_address_t peer_ip;
	int is_ipv6;
#else
	ip4_address_t ipaddr;
#endif
	if (0 > sockfd)
	{
		return API_EBADF;
	}

	con = socket_sd_to_tcp_structure(sockfd);

	if (0 == con)
	{
		return API_ENOTSOCK;
	}

	if (0 == addr)
	{
		return API_EINVAL;
	}

#if !defined(NETWORK_IPV6_SUPPORTED)
	if (AF_INET6 == addr->sa_family)
	{
		return API_EINVAL;
	}
#endif

#if !defined(NETWORK_IPV4_SUPPORTED)
	if (AF_INET == addr->sa_family)
	{
		return API_EINVAL;
	}
#endif

	if ((AF_INET != addr->sa_family) && ((AF_INET6 != addr->sa_family)))
	{
		return API_EINVAL;
	}

	if (!con->in_use)
	{
		return API_EBADF;
	}

//	if ((TCP_STATE_CLOSED != con->state) && (TCP_STATE_LISTEN != con->state))
//  Not sure how connect on a listening socket is supposed to work, but it looks like a can of worms, so just don't support it.
	if (TCP_STATE_CLOSED != con->state)
	{
		return API_EISCONN;
	}

	//res = tcp_user_initiate_connect(con, ntohl(in_addr->sin_addr.s_addr), ntohs(in_addr->sin_port));
#if defined(NETWORK_IPV6_SUPPORTED)
	is_ipv6 = (AF_INET6 == in_addr->sin_family);

	if (is_ipv6)
	{
		peer_ip = in_addr->sin6_addr.s6_addr;
	}
	else
	{
		SET_IPv4_Addr(peer_ip, ntohl(in_addr->sin_addr.s_addr));
	}
	res = tcp_user_initiate_connect(con, &peer_ip, ntohs(in_addr->sin_port), is_ipv6);
#else
	ipaddr = ntohl(in_addr->sin_addr.s_addr);
	res = tcp_user_initiate_connect(con, &ipaddr, ntohs(in_addr->sin_port), 0);
#endif

	if (0 > res)
	{
		return API_ENETUNREACH;
	}

	if (0 == (flags & MSG_DONTWAIT)) // Blocking call.
	{
		tcp_connection_wait_output(con, OS_SYS_MS_TO_TICKS(TCP_CONNECTION_ESTABLISH_MS));
	}

	if (TCP_STATE_ESTABLISHED == con->state)
	{
		return 0;
	}

	if (con->resource_problem)
	{
		return API_ENOMEM;
	}

	if (con->connection_reset)
	{
		return API_ECONNREFUSED;
	}

	if (0 != (flags & MSG_DONTWAIT)) // Non-blocking call.
	{
			return API_EINPROGRESS;
	}

	return API_ETIMEDOUT;
}
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
int udp_connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen)
{
	int res;
	udp_socket_t *udps;
	struct sockaddr_in *in_addr = (struct sockaddr_in *)addr;

#if !defined(NETWORK_IPV6_SUPPORTED)
	if (AF_INET6 == addr->sa_family)
	{
		return API_EINVAL;
	}
#endif

	if ((AF_INET != addr->sa_family) && (AF_INET6 != addr->sa_family))
	{
		return API_EINVAL;
	}

	if (0 > sockfd)
	{
		return API_EBADF;
	}

	udps = socket_sd_to_udp_structure(sockfd);
	if (0 != udps) // UDP socket.
	{
		udp_lock_socket(udps);
		if (udps->in_use)
		{
			if (udps->is_connected)
			{
				res = API_EISCONN;
			}
			else
			{
#if defined(NETWORK_IPV6_SUPPORTED)
				udps->is_ipv6 = (AF_INET6 == addr->sa_family);
				if (udps->is_ipv6)
				{
					udps->their_ip_address = in_addr->sin6_addr.s6_addr;
				}
				else
				{
					SET_IPv4_Addr(udps->their_ip_address, ntohl(in_addr->sin_addr.s_addr));
				}
#else
				udps->their_ip_address = ntohl(in_addr->sin_addr.s_addr);
#endif
				udps->their_port = ntohs(in_addr->sin_port);
				udps->is_connected = 1;
				res = 0;
			}
		}
		else
		{
			res = API_EBADF;
		}
		udp_unlock_socket(udps);
		return res;
	}
	return API_ENOTSOCK;
}
#endif

// An implementation of connect().
// The flags argument may have MSG_DONTWAIT set to make the call non-blocking.
int socket_connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen, int flags)
{
#if defined(NETWORK_TCP_SUPPORTED)
	if (socket_is_tcp(sockfd))
	{
		return tcp_connect(sockfd, addr, addrlen, flags);
	}
#endif
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	return udp_connect(sockfd, addr, addrlen);
#else
#endif
}

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
ssize_t socket_sendto(int sockfd, const void *buf, size_t len, int flags, const struct sockaddr *dest_addr, socklen_t addrlen)
{
	int res;
	struct sockaddr_in *in_addr = (struct sockaddr_in *)dest_addr;
#if !defined(NETWORK_IPV6_SUPPORTED)
	ip4_address_t ipaddr;
#endif
	udp_socket_t *udps;

	if (0 > sockfd)
	{
		return API_EBADF;
	}

#if !defined(NETWORK_IPV6_SUPPORTED)
	if (AF_INET6 == dest_addr->sa_family)
	{
		return API_EINVAL;
	}
#endif

#if !defined(NETWORK_IPV4_SUPPORTED)
	if (AF_INET == dest_addr->sa_family)
	{
		return API_EINVAL;
	}
#endif

	if ((0 != dest_addr) && (AF_INET != dest_addr->sa_family))
	{
		return API_EINVAL;
	}

	udps = socket_sd_to_udp_structure(sockfd);
	if (0 != udps) // UDP socket.
	{
		udp_lock_socket(udps);
		if (udps->in_use)
		{
			if (0 == in_addr)
			{
				if (udps->is_connected)
				{
					res = udp_send_packet_to(udps, (const uint8_t *)buf, len, &(udps->their_ip_address), udps->their_port);
				}
				else
				{
					res = API_ENOTCONN;
				}
			}
			else
			{
#if defined(NETWORK_IPV6_SUPPORTED)
				udps->is_ipv6 = (AF_INET6 == in_addr->sin_family);
				res = udp_send_packet_to(udps, (const uint8_t *)buf, len, &(in_addr->sin6_addr.s6_addr), ntohs(in_addr->sin_port));
#else
				ipaddr = ntohl(in_addr->sin_addr.s_addr);
				res = udp_send_packet_to(udps, (const uint8_t *)buf, len, &ipaddr, ntohs(in_addr->sin_port));
#endif
			}
		}
		else
		{
			res = API_EBADF;
		}
		udp_unlock_socket(udps);

		return res;
	}
	return API_EBADF;
}

ssize_t socket_recvfrom(int sockfd, void *buf, size_t len, int flags, struct sockaddr *src_addr, socklen_t *addrlen)
{
	int res;
	struct sockaddr_in *in_addr = (struct sockaddr_in *)src_addr;
	ip_address_t ip_address;
	uint16_t port;
	udp_socket_t *udps;
	int is_ipv6 = 0;

	if (0 > sockfd)
	{
		return API_EBADF;
	}

	udps = socket_sd_to_udp_structure(sockfd);
	if (0 != udps) // UDP socket.
	{
		do {
			udp_lock_socket(udps);
			if (udps->in_use)
			{
				res = udp_retrieve_input_packet(udps, buf, len, &ip_address, &port, &is_ipv6);
				if (res >= 0)
				{
					if (0 != in_addr)
					{
#if defined(NETWORK_IPV6_SUPPORTED)
						in_addr->sin_family = is_ipv6 ? AF_INET6 : AF_INET;
						in_addr->sin6_addr.s6_addr = ip_address;
#else
						in_addr->sin_family = AF_INET;
						in_addr->sin_addr.s_addr = htonl(ip_address);
#endif
						in_addr->sin_port = htons(port);
					}

					if (0 != addrlen)
					{
						*addrlen = sizeof(struct sockaddr_in);
					}
				}
				else
				{
					if (NETWORK_ERROR_WOULDBLOCK == res)
					{
						res = API_EAGAIN;
					}
					else
					{
						res = API_EINVAL;
					}
				}
			}
			else
			{
				res = API_EBADF;
			}
			udp_unlock_socket(udps);

			if ((API_EAGAIN == res) && (0 == (flags & MSG_DONTWAIT)))
			{
				udp_socket_wait_input(udps, OS_SYS_TIMEOUT_FOREVER);
			}

		} while ((API_EAGAIN == res) && (0 == (flags & MSG_DONTWAIT)));

		return res;
	}
	return API_EBADF;
}
#endif

ssize_t socket_send(int sockfd, const void *buf, size_t len, int flags)
{
	if (0 > sockfd)
	{
		return API_EBADF;
	}

#if defined(NETWORK_TCP_SUPPORTED)
	if (socket_is_tcp(sockfd)) // TCP Socket.
	{
		if (0 == (flags & MSG_DONTWAIT))
		{
			return write_tcp_socket_blocking(sockfd, buf, len);
		}
		else
		{
			return write_tcp_socket_nonblocking(sockfd, buf, len);
		}
	}
#endif
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	return socket_sendto(sockfd, buf, len, flags, 0, 0);
#endif
	return API_ENOTSOCK;
}

ssize_t socket_recv(int sockfd, void *buf, size_t len, int flags)
{
	if (0 > sockfd)
	{
		return API_EBADF;
	}

#if defined(NETWORK_TCP_SUPPORTED)
	if (socket_is_tcp(sockfd)) // TCP Socket.
	{
		if (0 == (flags & MSG_DONTWAIT))
		{
			if (0 == (flags & MSG_WAITALL))
			{
				return read_tcp_socket_blocking(sockfd, buf, len);

			}
			else
			{
				return socket_readen_blocking(sockfd, buf, len);
			}
		}
		else
		{
			return read_tcp_socket_nonblocking(sockfd, buf, len);
		}
	}
#endif
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	return socket_recvfrom(sockfd, buf, len, flags, 0, 0);
#endif
	return API_ENOTSOCK;
}

int getsockopt(int sockfd, int level, int optname, void *optval, socklen_t *optlen)
{
#if defined(NETWORK_TCP_SUPPORTED)
 	tcp_connection_t *con = 0;
#endif

	if (0 > sockfd)
	{
		return API_EBADF;
	}

#if defined(NETWORK_TCP_SUPPORTED)
	con = socket_sd_to_tcp_structure(sockfd);
#endif

	if ((0 == optval) || (0 == *optlen))
	{
		return API_EFAULT;
	}

	if (SOL_SOCKET == level)
	{
		switch(optname)
		{
#if defined(NETWORK_TCP_SUPPORTED)
#if defined(TCP_KEEPALIVE)
		case SO_KEEPALIVE:
			if (0 == con)
			{
				return API_ENOTSOCK;
			}
			if (sizeof(int) != *optlen)
			{
				return API_EINVAL;
			}
			*(int *)optval = con->keep_alive;
			return 0;
#endif
		case SO_LINGER:
			if (0 == con)
			{
				return API_ENOTSOCK;
			}

			if (sizeof(struct linger) != *optlen)
			{
				return API_EINVAL;
			}
			((struct linger *)optval)->l_onoff = con->linger;
			((struct linger *)optval)->l_linger = (con->linger_timeout_ms / 1000);
			return 0;
#endif
		default:
			return API_ENOPROTOOPT;
		}
	}

#if defined(NETWORK_TCP_SUPPORTED)
	if (IPPROTO_TCP == level)
	{
		if (0 == con)
		{
			return API_ENOTSOCK;
		}

		switch(optname)
		{
#if defined(TCP_KEEPALIVE)
		case TCP_KEEPIDLE:
			if (sizeof(int) != *optlen)
			{
				return API_EINVAL;
			}
			*(int *)optval = con->keepalive_idle;
			return 0;

		case TCP_KEEPINTVL:
			if (sizeof(int) != *optlen)
			{
				return API_EINVAL;
			}
			*(int *)optval = con->keepalive_interval;
			return 0;

		case TCP_KEEPCNT:
			if (sizeof(int) != *optlen)
			{
				return API_EINVAL;
			}
			*(int *)optval = con->keepalive_retries;
			return 0;
#endif
		default:
			return API_ENOPROTOOPT;
		}
	}
#endif
	return API_EINVAL;
}

int setsockopt(int sockfd, int level, int optname, const void *optval, socklen_t optlen)
{
#if defined(NETWORK_TCP_SUPPORTED)
 	tcp_connection_t *con = 0;
#endif

	if (0 > sockfd)
	{
		return API_EBADF;
	}

#if defined(NETWORK_TCP_SUPPORTED)
	con = socket_sd_to_tcp_structure(sockfd);
#endif

	if (0 == optval)
	{
		return API_EFAULT;
	}

	if (SOL_SOCKET == level)
	{
		switch(optname)
		{
#if defined(NETWORK_TCP_SUPPORTED)
#if defined(TCP_KEEPALIVE)
		case SO_KEEPALIVE:
			if (0 == con)
			{
				return API_ENOTSOCK;
			}
			if (sizeof(int) != optlen)
			{
				return API_EINVAL;
			}
			con->keep_alive = *(int *)optval;
			return 0;
#endif
			break;
		case SO_LINGER:
			if (0 == con)
			{
				return API_ENOTSOCK;
			}

			if (sizeof(struct linger) != optlen)
			{
				return API_EINVAL;
			}
			tcp_lock_connection(con);
			con->linger = ((struct linger *)optval)->l_onoff;
			con->linger_timeout_ms = 1000 * ((struct linger *)optval)->l_linger;
			tcp_unlock_connection(con);
			return 0;
#endif
		default:
			return API_ENOPROTOOPT;
		}
	}

#if defined(NETWORK_TCP_SUPPORTED)
	if (IPPROTO_TCP == level)
	{
		if (0 == con)
		{
			return API_ENOTSOCK;
		}

		switch(optname)
		{
#if defined(TCP_KEEPALIVE)
		case TCP_KEEPIDLE:
			if (sizeof(int) != optlen)
			{
				return API_EINVAL;
			}
			con->keepalive_idle = *(int *)optval;
			return 0;

		case TCP_KEEPINTVL:
			if (sizeof(int) != optlen)
			{
				return API_EINVAL;
			}
			con->keepalive_interval = *(int *)optval;
			return 0;

		case TCP_KEEPCNT:
			if (sizeof(int) != optlen)
			{
				return API_EINVAL;
			}
			con->keepalive_retries = *(int *)optval;
			return 0;
#endif
		default:
			return API_ENOPROTOOPT;
		}
	}
#endif
	return API_EINVAL;
}

#if defined(NETWORK_TCP_SUPPORTED)
int socket_shutdown(int sockfd, int how)
{
	tcp_connection_t *con;

	if (0 > sockfd)
	{
		return API_EBADF;
	}

	if (SHUT_WR != how)
	{
		return API_EINVAL;
	}

	con = socket_sd_to_tcp_structure(sockfd);

	if (0 != con)
	{
		return tcp_shutdown(con);

		//return 0;
	}

	return API_ENOTSOCK;
}
#endif

void socket_debug_print(int sd)
{
#if defined(NETWORK_TCP_SUPPORTED)
	tcp_connection_t *con;
#endif
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udp_socket_t *udps;
#endif

	PRINTF("%s(%d): ", __FUNCTION__, sd);

	if (0 > sd)
	{
		return;
	}

#if defined(NETWORK_TCP_SUPPORTED)
	con = socket_sd_to_tcp_structure(sd);

	if (0 != con)
	{
		PRINTF("TCP con[%d] state = %u (%s) in_use = %u ",
				sd - TCP_SOCKET_NUMBER_OFFSET, con->state, tcp_get_state_name(con->state), con->in_use);
		PRINTF("(in = %u, out = %u, wait_ack = %u) ", con->input_bytes_in_buffer, con->output_bytes_in_buffer, con->bytes_awaiting_ack);
		PRINTF("all_received = %d all_transmitted = %d\r\n", con->statistics_all_received, con->statistics_all_transmitted);
		return;
	}
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udps = socket_sd_to_udp_structure(sd);
	if (0 != udps)
	{
		PRINTF("UDP socket[%d] in_use = %u\r\n", sd - UDP_SOCKET_NUMBER_OFFSET, udps->in_use);
		return;
	}
#endif
	PUTS("Does not seem to be a valid socket.\r\n");
}

#endif // #if defined(NETWORK_TCP_SUPPORTED) || defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)

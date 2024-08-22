/*
* socket_select.c
*
*  Created on: Dec 22, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2022.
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


// A simple replacement for the select() / poll() functions to be able to wait for events on multiple sockets.
// Trying to keep it simple to fit be manageable with the resources of a small embedded system.

#include <network_config.h>

#if defined(NETWORK_SOCKET_SELECT_SUPPORTED) && (defined(NETWORK_TCP_SUPPORTED) || defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED))

#include <string.h>
#include <os_sys.h>
#include <socket_select.h>
#include <api_error.h>

#if defined(NETWORK_TCP_SUPPORTED)
#include <tcp_internals.h>
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
#include <udp_api.h>
#endif

#include <printing.h>
// ------------------------------------ Support Functions ---------------------------------------------------
void socket_select_add_sd_to_set(socket_set_t *set, int sd)
{
	socket_set_t mask = ((socket_set_t)1) << sd;
	*set |= mask;
}

void socket_select_remove_sd_from_set(socket_set_t *set, int sd)
{
	socket_set_t mask = ((socket_set_t)1) << sd;
	*set &= ~mask;
}
// ----------------------------------
#if defined(NETWORK_TCP_SUPPORTED)
void tcp_signal_multi_socket_monitoring(void *h, tcp_connection_t *con, int is_rd)
{
	int sd;
	int f = 0;
	socket_set_t mask;
	select_handle_t *handle;

	// PRINTF("tcp_signal_multi_socket_monitoring(%p, %p, %d)\r\n", h, con, is_rd);

	if (0 == h)
	{
		return;
	}

	handle = (select_handle_t *)h;
	sd = TCP_SOCKET_NUMBER_OFFSET + tcp_index_of_connection(con);
	//PRINTF("sd = %d\r\n", sd);

	mask = ((socket_set_t)1) << sd;

	if (is_rd && (0 != (mask & handle->wait_sets.read_set)))
	{
		f = 1;
	}

	if ((!is_rd) && (0 != (mask & handle->wait_sets.write_set)))
	{
		f = 1;
	}

	if (f)
	{
		//PUTS("Posting semaphore.....\r\n");
		OS_SYS_POSTSEMAPHORE(handle->s);
	}
}
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
void udp_signal_multi_socket_monitoring(void *h, udp_socket_t *udps, int is_rd)
{
	int sd;
	int f = 0;
	socket_set_t mask;
	select_handle_t *handle;

	if (0 == h)
	{
		return;
	}

	handle = (select_handle_t *)h;
	sd = udp_index_of_socket(udps);
	mask = ((socket_set_t)1) << sd;

	if (is_rd && (0 != (mask & handle->wait_sets.read_set)))
	{
		f = 1;
	}

	if ((!is_rd) && (0 != (mask & handle->wait_sets.write_set)))
	{
		f = 1;
	}

	if (f)
	{
		OS_SYS_POSTSEMAPHORE(handle->s);
	}
}
#endif

int is_socket_writable(int sd)
{
#if defined(NETWORK_TCP_SUPPORTED)
	tcp_connection_t *con;
#endif
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udp_socket_t *udps;
#endif

#if defined(NETWORK_TCP_SUPPORTED)
	con = socket_sd_to_tcp_structure(sd);
	if (0 != con) // A TCP socket.
	{
		return tcp_is_writable(con);
	}
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udps = socket_sd_to_udp_structure(sd);
	if (0 != udps) // UDP socket.
	{
		return udp_is_writable(udps);
	}
#endif

	return 0;
}

int is_socket_readable(int sd)
{
#if defined(NETWORK_TCP_SUPPORTED)
	tcp_connection_t *con;
#endif
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udp_socket_t *udps;
#endif

#if defined(NETWORK_TCP_SUPPORTED)
	con = socket_sd_to_tcp_structure(sd);
	if (0 != con) // A TCP socket.
	{
		if (tcp_is_readable(con))
		{
			return 1;
		}

		if (TCP_STATE_LISTEN == con->state)
		{
			if (tcp_check_if_incoming_connected(con->connection_details.our_port))
			{
				return 1; // A listening socket should show up as 'readable' by select()-type functions, if it is ready for accept().
			}
		}

		return 0;
	}
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udps = socket_sd_to_udp_structure(sd);
	if (0 != udps) // UDP socket.
	{
		return udp_is_readable(udps);
	}
#endif

	return 0;
}
// ---------------------------------------- API Functions ---------------------------------------------------
// Initialize the select_handle structure to make it usable.
int socket_select_handle_init(select_handle_t *handle)
{
	OS_SYS_ASSERT(0 != handle);
	memset(handle, 0, sizeof(select_handle_t));
	OS_SYS_CREATESEMAPHORE(handle->s, 0);
	return 0;
}

// Clean up after a select_handle structure is no longer needed.
int socket_select_handle_release(select_handle_t *handle)
{
	int sd;

	OS_SYS_ASSERT(0 != handle);

	while (0 != handle->wait_sets.write_set)
	{
		sd = FIND_FIRST_IN_SOCKET_SET(handle->wait_sets.write_set);
		socket_select_handle_remove_sd(handle, sd);
	}

	while (0 != handle->wait_sets.read_set)
	{
		sd = FIND_FIRST_IN_SOCKET_SET(handle->wait_sets.read_set);
		socket_select_handle_remove_sd(handle, sd);
	}

	return 0;
}

int socket_select_handle_add_sd(select_handle_t *handle, int sd, int monitor_read, int monitor_write)
{
	int res = API_ENOTSOCK;
#if defined(NETWORK_TCP_SUPPORTED)
	tcp_connection_t *con;
#endif
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udp_socket_t *udps;
#endif

	OS_SYS_ASSERT(0 != handle);

	if (0 > sd)
	{
		return API_EBADF;
	}

#if defined(NETWORK_TCP_SUPPORTED)
	con = socket_sd_to_tcp_structure(sd);
	if (0 != con) // A TCP socket.
	{
		if (0 == con->wait_handle)
		{
			con->wait_handle = handle;
			res = 0;
		}
		else
		{
			res = API_EBUSY;
		}
	}
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udps = socket_sd_to_udp_structure(sd);
	if (0 != udps) // UDP socket.
	{
		if (0 == udps->wait_handle)
		{
			udps->wait_handle = handle;
			res = 0;
		}
		else
		{
			res = API_EBUSY;
		}
	}
#endif

	if (0 == res)
	{
		if (monitor_read)
		{
			socket_select_add_sd_to_set(&(handle->wait_sets.read_set), sd);
		}

		if (monitor_write)
		{
			socket_select_add_sd_to_set(&(handle->wait_sets.write_set), sd);
		}
	}
	return res;
}

int socket_select_handle_remove_sd(select_handle_t *handle, int sd)
{
	int res = API_ENOTSOCK;
#if defined(NETWORK_TCP_SUPPORTED)
	tcp_connection_t *con;
#endif
#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udp_socket_t *udps;
#endif

	OS_SYS_ASSERT(0 != handle);

	if (0 > sd)
	{
		return API_EBADF;
	}

#if defined(NETWORK_TCP_SUPPORTED)
	con = socket_sd_to_tcp_structure(sd);
	if (0 != con) // A TCP socket.
	{
		if (handle == con->wait_handle)
		{
			con->wait_handle = 0;
			res = 0;
		}
		else
		{
			res = API_EINVAL;
		}
	}
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
	udps = socket_sd_to_udp_structure(sd);
	if (0 != udps) // UDP socket.
	{
		if (handle == udps->wait_handle)
		{
			udps->wait_handle = 0;
			res = 0;
		}
		else
		{
			res = API_EINVAL;
		}
	}
#endif

	socket_select_remove_sd_from_set(&(handle->wait_sets.read_set), sd);
	socket_select_remove_sd_from_set(&(handle->wait_sets.write_set), sd);

	return res;
}

// Check if sd was reported as readable or writable by the last call to socket_select().
int socket_select_check_result(const socket_rw_sets_t *result_sets, int sd, int *is_readable, int *is_writeable)
{
	socket_set_t mask;

	OS_SYS_ASSERT(0 != result_sets);

	if (sd < 0 )
	{
		return API_EBADF;
	}

	if (sd >= NETWORD_MAX_NUMBER_OF_SDS)
	{
		return API_ENOTSOCK;
	}

	// Should we do other checks if sd was even checked by socket_select()?
	mask = ((socket_set_t)1) << sd;
	*is_readable = (0 != (mask & result_sets->read_set));
	*is_writeable = (0 != (mask & result_sets->write_set));

	return 0;
}

// Retrieve the next sd from the set reported as writable and remove it from the set.
// If there are no more writable sockets this function returns API_EAGAIN.
int socket_select_retrieve_writeable(socket_rw_sets_t *result_sets)
{
	int sd;
	socket_set_t mask;
	OS_SYS_ASSERT(0 != result_sets);
	if (0 == result_sets->write_set)
	{
		return API_EAGAIN;
	}
	sd = FIND_FIRST_IN_SOCKET_SET(result_sets->write_set);
	mask = ((socket_set_t)1) << sd;
	result_sets->write_set &= ~mask;
	return sd;
}

// Retrieve the next sd from the set reported as readable and remove it from the set.
// If there are no more readable sockets this function returns API_EAGAIN.
int socket_select_retrieve_readable(socket_rw_sets_t *result_sets)
{
	int sd;
	socket_set_t mask;
	OS_SYS_ASSERT(0 != result_sets);
	if (0 == result_sets->read_set)
	{
		return API_EAGAIN;
	}
	sd = FIND_FIRST_IN_SOCKET_SET(result_sets->read_set);
	mask = ((socket_set_t)1) << sd;
	result_sets->read_set &= ~mask;
	return sd;
}

int socket_select(select_handle_t *handle, socket_rw_sets_t *result_sets, OS_SYS_Time timeout)
{
	int sd;
	int res;
	int success = 0;
	socket_set_t mask;
	socket_set_t check_set;
	socket_set_t res_set;
	OS_SYS_Time start_time = OS_SYS_GET_TIME_TICKS();
	OS_SYS_Time now;
	OS_SYS_Time elapsed;
	OS_SYS_Time remaining_time;

	OS_SYS_ASSERT(0 != handle);
	OS_SYS_ASSERT(0 != result_sets);

	result_sets->read_set = 0;
	result_sets->write_set = 0;

	while (1)
	{
		check_set = handle->wait_sets.read_set;
		res_set = 0;
		while (0 != check_set)
		{
			sd = FIND_FIRST_IN_SOCKET_SET(check_set);
			// PRINTF("Checking %d for write\r\n", sd);
			mask = ((socket_set_t)1) << sd;
			if (is_socket_readable(sd))
			{
				res_set |= mask;
				success = 1;
			}
			check_set &= ~mask;
		}

		result_sets->read_set = res_set;

		check_set = handle->wait_sets.write_set;
		res_set = 0;
		while (0 != check_set)
		{
			sd = FIND_FIRST_IN_SOCKET_SET(check_set);
			// PRINTF("Checking %d for read\r\n", sd);
			mask = ((socket_set_t)1) << sd;
			if (is_socket_writable(sd))
			{
				res_set |= mask;
				success = 1;
			}
			check_set &= ~mask;
		}

		result_sets->write_set = res_set;

		if (success)
		{
			return 0;
		}

		if (OS_SYS_TIMEOUT_FOREVER == timeout)
		{
			remaining_time = timeout;
		}
		else
		{
			now = OS_SYS_GET_TIME_TICKS();
			elapsed = now - start_time;
			if (elapsed >= timeout)
			{
				return API_ETIMEDOUT;
			}
			else
			{
				remaining_time = timeout - elapsed;
			}
		}

		res = OS_SYS_GETSEMAPHORE(handle->s, remaining_time);
		(void)res;
		// PRINTF("OS_SYS_GETSEMAPHORE() = %d\r\n", res);

	}
}
#endif

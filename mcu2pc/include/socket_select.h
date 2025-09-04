/*
* sock_select.h
*
*  Created on: Dec 22, 2020
*      Author: Andras Zsoter
*
*       Copyright (c) Andras Zsoter 2020-2025.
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

#ifndef SOCKET_SELECT_H_
#define SOCKET_SELECT_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <network_config.h>

#if defined(NETWORK_SOCKET_SELECT_SUPPORTED) && (defined(NETWORK_TCP_SUPPORTED) || defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED))

#include <os_sys.h>

#if defined(NETWORK_TCP_SUPPORTED)
#include <tcp_config.h>
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
#include <udp_config.h>
#define NETWORD_MAX_NUMBER_OF_SDS ((UDP_SOCKET_NUMBER_OFFSET) + (MAX_NUMBER_OF_UDP_SOCKETS))
#else
#define NETWORD_MAX_NUMBER_OF_SDS (MAX_NUMBER_OF_TCP_CONNECTIONS)
#endif

#if (NETWORD_MAX_NUMBER_OF_SDS <= 32)
typedef uint32_t socket_set_t;
#define FIND_FIRST_IN_SOCKET_SET(SET) CTZL_FUNCTION((SET))
#elif (NETWORD_MAX_NUMBER_OF_SDS <= 64)
typedef uint64_t socket_set_t;
#define FIND_FIRST_IN_SOCKET_SET(SET) CTZLL_FUNCTION((SET))
#else
#error Currently the maximum number of sockets supportted by socket_select() is only 64.
#endif

struct socket_rw_sets
{
	socket_set_t write_set;
	socket_set_t read_set;
};
typedef struct socket_rw_sets socket_rw_sets_t;

struct select_handle
{
	OS_SYS_Semaphore s;
	socket_rw_sets_t wait_sets;
};

typedef struct select_handle select_handle_t;

extern int socket_select_handle_init(select_handle_t *handle);
extern int socket_select_handle_release(select_handle_t *handle);
extern int socket_select_handle_add_sd(select_handle_t *handle, int sd, int monitor_read, int monitor_write);
extern int socket_select_handle_remove_sd(select_handle_t *handle, int sd);
extern int socket_select_check_result(const socket_rw_sets_t *result_sets, int sd, int *is_readable, int *is_writeable);
extern int socket_select_retrieve_writeable(socket_rw_sets_t *result_sets);
extern int socket_select_retrieve_readable(socket_rw_sets_t *result_sets);
extern int socket_select(select_handle_t *handle, socket_rw_sets_t *result_sets, OS_SYS_Time timeout);

#endif

#ifdef __cplusplus
}
#endif

#endif /* SOCKET_SELECT_H_ */

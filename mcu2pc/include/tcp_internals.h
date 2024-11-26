/*
* tcp_internals.h
*
*  Created on: Nov 15, 2020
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

#ifndef TCP_INTERNALS_H_
#define TCP_INTERNALS_H_

#include <stdint.h>
#include <network.h>
#include <tcp_config.h>
#include <tcp.h>
#if defined(TCP_USE_MANAGED_BUFFERS)
#include <managed_buffers.h>
#endif
#if defined(TCP_USE_CIRCULAR_BUFFERS)
#include <circular_fifo.h>
#endif
// These seem to come from various RFCs, e.g. RFC1122.
#define TCP_DEFAULT_MSS 536
#define TCP_DEFAULT_MTU 576

#if !defined(TCP_MSS)
#define TCP_MSS TCP_DEFAULT_MSS
#endif

#if ((MANAGED_BUFFER_SIZE) < (TCP_MSS))
#error Managed buffers need to be able to hold at least TCP_MSS number of bytes.
#endif



// https://en.wikipedia.org/wiki/Transmission_Control_Protocol#/media/File:Tcp_state_diagram_fixed_new.svg
enum tcp_state
{
	TCP_STATE_CLOSED = 0,
	TCP_STATE_LISTEN = 1,
	TCP_STATE_SYN_SENT = 2,
	TCP_STATE_SYN_RECEIVED = 3,
	TCP_STATE_ESTABLISHED = 4,
	TCP_STATE_FIN_WAIT1 = 5,
	TCP_STATE_FIN_WAIT2 = 6,
	TCP_STATE_CLOSING = 7,
	TCP_STATE_TIME_WAIT = 8,
	TCP_STATE_CLOSE_WAIT = 9,
	TCP_STATE_LASTACK = 10,
};
typedef enum tcp_state tcp_state_t;

// Data structure representing a TCP connection (the insides of a "socket").
struct tcp_connection
{
	void *wait_handle;	// For monitoring multiple sockets at the same time, as with select()-type functions.
	uint32_t our_seqno;
	uint32_t their_seqno;
	uint32_t last_seqno;
	uint32_t their_window_size;
	uint32_t their_timestamp;
	uint32_t retransmit_timer_ms;
	uint32_t timeout_timer_ms;
	uint32_t linger_timeout_ms;
	uint32_t last_data_transmit_time_ms;
	// -----------------------------------------------------------------------
	uint32_t rto_ms; 	// Retransmission timeout, used for resetting the retransmit timer.
	uint32_t srtt_ms;	// Smoothed Round Trip Time.
	uint32_t rttvar_ms;	// Round Trip Time Variation.
	// -----------------------------------------------------------------------
#if defined(TCP_KEEPALIVE)
	uint32_t keepalive_idle;		// Seconds
	uint32_t keepalive_interval;	// Seconds
	uint32_t keepalive_retries;
#endif
	uint32_t order;	// Used for marking in what order connections were established.
	uint32_t last_input; // Last input time. System up time in seconds.
	network_packet_info_t connection_details;
#if defined(TCP_USE_MANAGED_BUFFERS)
	buffer_header_t *input_buffers[NUMBER_OF_TCP_INPUT_BUFFERS];
	buffer_header_t *output_buffers[NUMBER_OF_TCP_OUTPUT_BUFFERS];
#endif
#if defined(TCP_USE_CIRCULAR_BUFFERS)
	circular_fifo_t input_buffer;
	circular_fifo_t output_buffer;
#endif
	uint32_t input_bytes_in_buffer;
	uint32_t output_bytes_in_buffer;
	uint32_t bytes_awaiting_ack;
	uint32_t statistics_all_received;
	uint32_t statistics_all_transmitted;
	uint16_t out_flags;
	uint16_t mss;	// MSS value that may be negotiated.
	uint16_t retransmit_count;
#if defined(TCP_USE_MANAGED_BUFFERS)
	uint8_t read_input_buffer_index;
	uint8_t write_input_buffer_index;
	uint8_t read_output_buffer_index;
	uint8_t write_output_buffer_index;
#endif
	tcp_state_t state;
	int backlog;						// Used for listening sockets.
	unsigned int in_use:1;				// Connection structure is in use.
	unsigned int user_close:1;			// User has requested the socket to close.
	unsigned int shutdown_transmitter:1; // User requested to shut down the transmitter.
	unsigned int newly_established:1;	// Newly established connection (not yet consumed by an accep()).
	unsigned int incoming:1;			// When the peer connects to a listening socket.
	unsigned int connection_reset:1;    // Connection was reset by the other side.
	unsigned int resource_problem:1;	// Failed to allocate buffers, etc. when the connection was made.
	unsigned int zero_window:1;			// The last window size we have sent was 0.
	unsigned int use_timestamps:1;		// Use time stamps.
	unsigned int rtt_is_valid:1;		// RTT variables are valid.
	unsigned int linger:1;				// Linger is ON.
#if defined(TCP_KEEPALIVE)
	unsigned int keep_alive:1;			// Keepalive on/off.
#endif
};
typedef struct tcp_connection tcp_connection_t;

// Global state of the TCP machinery.
struct tcp_globals
{
	OS_SYS_Semaphore tcp_lock; // Lock to lock the TCP machinery.
	uint32_t order;            // For ordering connections as they are established.
	uint32_t tcp_iss;          // Initial Send Sequence Number. https://tools.ietf.org/html/rfc793
};
typedef struct tcp_globals tcp_globals_t;

// ------------------------------------------------------------
extern tcp_globals_t TCP_Globals;
extern tcp_connection_t tcp_connections[];
extern void lock_tcp(void);
extern void unlock_tcp(void);
// ------------------------------------------------------------
extern int create_tcp_segment_header(const network_packet_info_t *np, tcp_segment_header_t *oh, uint16_t extra_options_length, uint32_t flags, uint16_t win, uint32_t seq, uint32_t ack);
extern int create_sync_header(tcp_connection_t *con, tcp_segment_header_t *oh, uint16_t flags, uint16_t win);
extern int create_probe_header(tcp_connection_t *con, tcp_segment_header_t *oh);
extern const char *tcp_get_state_name(tcp_state_t state);
extern void tcp_change_state(tcp_connection_t *con, tcp_state_t new_state);
extern int tcp_terminate_connection_unexpectedly(tcp_connection_t *con);
// ------------------------------------------------------------
extern void tcp_lock_connection(tcp_connection_t *con);
extern void tcp_unlock_connection(tcp_connection_t *con);
extern void tcp_connection_signal_input(tcp_connection_t *con);
extern int  tcp_connection_wait_input(tcp_connection_t *con, OS_SYS_Time time_out);
extern void tcp_connection_signal_output(tcp_connection_t *con);
extern int  tcp_connection_wait_output(tcp_connection_t *con, OS_SYS_Time time_out);
extern void tcp_connection_reset_output(tcp_connection_t *con);
extern int tcp_count_dependents(tcp_connection_t *con);
extern void tcp_cull_dependents(tcp_connection_t *con);

extern int tcp_copy_data(uint8_t *to, const uint8_t *from, int space, int length);
extern int tcp_index_of_connection(const tcp_connection_t *con);
extern tcp_connection_t *find_tcp_connection(const network_packet_info_t *np, uint16_t flags);
extern tcp_connection_t *find_listening_tcp_connection(uint16_t port);
extern int tcp_check_if_incoming_connected(uint16_t port);
extern tcp_connection_t *tcp_find_newly_established_connection(uint16_t port);
extern tcp_connection_t *grab_an_unused_tcp_connection(void);
extern tcp_connection_t *tcp_find_port(uint16_t port);
extern void tcp_initialize_connection_structure(tcp_connection_t *con);
extern void tcp_cleanup_connection_structure(tcp_connection_t *con);
extern int tcp_allocate_buffers(tcp_connection_t *con);

extern int tcp_buffer_incoming_data(tcp_connection_t *con, const uint8_t *payload, int length);
extern int tcp_read_incoming_data(tcp_connection_t *con, uint8_t *destination, int length);

extern int tcp_buffer_outgoing_data(tcp_connection_t *con, const uint8_t *data, int length);
extern int tcp_retrieve_outgoing_data(tcp_connection_t *con, uint8_t *destination, int length);
extern int tcp_consume_outgoing_data(tcp_connection_t *con, int length);

extern uint16_t tcp_get_window_size(tcp_connection_t *con);
extern int tcp_buffers_init(void);
extern int tcp_data_init(void);

extern int tcp_prepare_buffer(tcp_connection_t *con, uint8_t *buffer);
extern int tcp_transmit_data(tcp_connection_t *con);
extern int tcp_send_syn(tcp_connection_t *con);
extern int tcp_periodic_init(void);
extern void tcp_process_time_sample(tcp_connection_t *con, uint32_t r_ms);
void tcp_back_off_rto(tcp_connection_t *con);
// ----------------- Interface between TCP internals and the application ----------------
extern int tcp_is_readable(const tcp_connection_t *con);
extern int tcp_is_writable(const tcp_connection_t *con);
extern int tcp_user_close(tcp_connection_t *con);
extern int tcp_user_read(tcp_connection_t *con, uint8_t *user_buffer, int length);
extern int tcp_user_write(tcp_connection_t *con, const uint8_t *user_buffer, int length);
extern int tcp_shutdown(tcp_connection_t *con);
extern int tcp_user_initiate_connect(tcp_connection_t *con, const ip_address_t *peer_address, uint16_t peer_port, int is_ipv6);
// --------------------------------------------------------------------------------------
extern int socket_is_tcp(int sd);
extern tcp_connection_t *socket_sd_to_tcp_structure(int sd);
#if defined(NETWORK_SOCKET_SELECT_SUPPORTED)
extern void tcp_signal_multi_socket_monitoring(void *h, tcp_connection_t *con, int is_rd);
#endif

#endif /* TCP_INTERNALS_H_ */

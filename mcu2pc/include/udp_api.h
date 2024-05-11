/*
 * udp_api.h
 *
 *  Created on: Dec 7, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
 */

#ifndef UDP_API_H_
#define UDP_API_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <network.h>
#include <udp_config.h>

struct udp_globals
{
	OS_SYS_Semaphore udp_lock; // Lock to lock the UDP machinery.
};

typedef struct udp_globals udp_globals_t;

struct udp_socket
{
	void *wait_handle;	// For monitoring multiple sockets at the same time, as with select()-type functions.
	DATA_ALIGN4(uint8_t input_buffer[UDP_MAX_PACKET_SIZE]);
	ip_address_t our_ip_address;
	ip_address_t their_ip_address;
	uint16_t input_length;
	uint16_t our_port;
	uint16_t their_port;
	unsigned int in_use:1;
	unsigned int input_is_valid:1;
	unsigned int is_connected:1;
#if defined(NETWORK_IPV6_SUPPORTED)
	unsigned int input_is_ipv6;
	unsigned int is_ipv6:1;
#endif
};
typedef struct udp_socket udp_socket_t;

extern udp_socket_t udp_sockets[];

extern void lock_udp(void);
extern void unlock_udp(void);

extern int udp_index_of_socket(const udp_socket_t *con);
extern void udp_lock_socket(udp_socket_t *con);
extern void udp_unlock_socket(udp_socket_t *con);
extern udp_socket_t *grab_an_unused_udp_socket(void);
extern void udp_cleanup_socket_structure(udp_socket_t *con);
extern udp_socket_t *udp_find_port(uint16_t port);
extern int udp_is_readable(const udp_socket_t *con);
extern int udp_is_writable(const udp_socket_t *con);
//extern udp_socket_t *find_udp_socket(uint16_t dest_port, ip4_address_t src_ip, uint16_t src_port);
extern int udp_send_packet_to(udp_socket_t *con, const uint8_t *src_buffer, int len, const ip_address_t *ip_address, uint16_t port);
extern int udp_socket_wait_input(udp_socket_t *con, OS_SYS_Time time_out);
extern int udp_retrieve_input_packet(udp_socket_t *con, uint8_t *dst_buffer, int len, ip_address_t *ip_address, uint16_t *port, int *is_ipv6);
extern int process_udp_socket_data(network_packet_info_t *np, const uint8_t *buffer, int length, uint8_t *output, int output_length);
extern int udp_init(void);

extern udp_socket_t *socket_sd_to_udp_structure(int sd);
#if defined(NETWORK_SOCKET_SELECT_SUPPORTED)
extern void udp_signal_multi_socket_monitoring(void *h, udp_socket_t *udps, int is_rd);
#endif

#ifdef __cplusplus
}
#endif

#endif /* UDP_API_H_ */

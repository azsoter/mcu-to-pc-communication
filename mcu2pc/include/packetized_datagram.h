/*
 * packetized_datagram.h
 *
 *  Created on: Oct 19, 2020
 *      Copyright (c) Andras Zsoter 2020-2025. All rights reserved.
 */

#ifndef PACKETIZED_DATAGRAM_H_
#define PACKETIZED_DATAGRAM_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <datagram_proto.h>

#if defined(CONFIG_USE_DATAGRAM_BASED_TRANSPORT)

#include <os_sys.h>
#include <packetized.h>

#define PACKETIZED_IOCTL_DATAGRAM_SEND_TIMED_ECHO_REQUEST		(PACKETIZED_IOCTL_DATAGRAM_XXXX + 0x0001)
#define PACKETIZED_IOCTL_DATAGRAM_GET_ECHO_REPLY_DELAY			(PACKETIZED_IOCTL_DATAGRAM_XXXX + 0x0002)
#define PACKETIZED_IOCTL_DATAGRAM_GET_RTTM						(PACKETIZED_IOCTL_DATAGRAM_XXXX + 0x0003)

#define INCOMING_QUEUE_SIZE 12
struct packetized_datagram_handler_dev
{
	DatagramHandler_t *dgHandler;
	PacketizedProtoHandler_t *pph;
	OS_SYS_Queue incoming_queue;
	void *queue_items[INCOMING_QUEUE_SIZE];
	uint8_t internal_buffer[1024];
};
typedef struct packetized_datagram_handler_dev packetized_datagram_handler_dev_t;

extern void packetized_datagram_ReceiverLoop(PacketizedProtoHandler_t *pph);
extern int packetized_datagram_InitConnection(PacketizedProtoHandler_t *pph, packetized_datagram_handler_dev_t *dev, DatagramHandler_t *dgh);

#endif // CONFIG_USE_DATAGRAM_BASED_TRANSPORT

#ifdef __cplusplus
}
#endif

#endif /* PACKETIZED_DATAGRAM_H_ */

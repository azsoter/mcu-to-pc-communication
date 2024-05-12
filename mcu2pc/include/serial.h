/*
 * serial.h
 *
 *  Created on: Aug 27, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
 *
 */

#ifndef SERIAL_H_
#define SERIAL_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <os_sys.h>
#include <stdint.h>

struct Serial {
	void *device;
	OS_SYS_Semaphore inputEvent;
	OS_SYS_Semaphore outputEvent;
	uint16_t head;
	uint16_t tail;
	uint16_t capacity;
	uint32_t rx_count;
	uint32_t tx_count;
	uint32_t rx_overruns;
	unsigned char *buffer;
};

typedef struct Serial Serial_t;

extern unsigned char serial_getchar(Serial_t *);
extern int serial_putchar_with_timeout(Serial_t *s, unsigned char c, OS_SYS_Time timeout);
extern void serial_putchar(Serial_t *s, unsigned char c);
extern void serial_puts(Serial_t *s, const char *txt);
extern void serial_send(Serial_t *s, const unsigned char *buffer, uint16_t count);

extern int Serial_Init(void);


#ifdef __cplusplus
}
#endif

#endif /* SERIAL_H_ */

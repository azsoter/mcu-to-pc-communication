/*
* serial.h
*
*  Created on: Aug 27, 2020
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

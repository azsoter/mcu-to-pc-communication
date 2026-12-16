/*
* background_worker.h
*
*  Created on: Dec 15, 2026
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2026.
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

#ifndef BACKGROUND_WORKER_H_
#define BACKGROUND_WORKER_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <os_sys.h>

#include <stdint.h>
#include <rtos.h>

#define BACKGROUND_CHORE_NONE       0x00
#define BACKGROUND_CHORE_CRC        0x01

struct background_chore
{
	uint8_t chore_type;
	int8_t busy;
	OS_SYS_Semaphore done;
	void *data;
	size_t data_length;
	uint32_t result;
};
typedef struct background_chore background_chore_t;

// These return 0 on success.
extern int start_background_crc_calculation(background_chore_t *chore, void *data, size_t length, OS_SYS_Time timeout);
extern int retrieve_crc_calculation_result(background_chore_t *chore, uint32_t *crc, OS_SYS_Time timeout);
extern int initialize_background_chore(background_chore_t *chore);

extern void background_worker_loop(void *p);

#ifdef __cplusplus
}
#endif

#endif /* BACKGROUND_WORKER_H_ */


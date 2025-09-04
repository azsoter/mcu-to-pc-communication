/*
* circular_fifo.h
*
*  Created on: Dec 18, 2020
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

#ifndef CIRCULAR_FIFO_H_
#define CIRCULAR_FIFO_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

struct circular_fifo
{
	volatile size_t write_index;
	volatile size_t read_index;
	size_t size;
	uint8_t *buffer;
};

typedef struct circular_fifo circular_fifo_t;

extern size_t circular_fifo_empty_space(const circular_fifo_t *fifo);
extern size_t circular_fifo_buffered_byte_count(const circular_fifo_t *fifo);
extern size_t circular_fifo_buffer_bytes(circular_fifo_t *fifo, const uint8_t *src, size_t count);
extern size_t circular_fifo_retrieve_bytes(const circular_fifo_t *fifo, uint8_t *dst, size_t count);
extern size_t circular_buffer_remove_bytes(circular_fifo_t *fifo, size_t count);
extern size_t circular_fifo_unbuffer_bytes(circular_fifo_t *fifo, uint8_t *dst, size_t count);
extern int initialize_circular_fifo(circular_fifo_t *fifo, uint8_t *buffer, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* CIRCULAR_FIFO_H_ */

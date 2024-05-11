/*
 * circular_fifo.h
 *
 *  Created on: Dec 18, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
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

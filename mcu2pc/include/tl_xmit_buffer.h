/*
 * tl_xmit_buffer.h
 *
 *  Created on: Dec 7, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
 */


#ifndef TL_XMIT_BUFFER_H_
#define TL_XMIT_BUFFER_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

extern uint8_t *get_tl_transmit_buffer(void);
extern void release_tl_transmit_buffer(uint8_t *buffer);

extern int tl_xmit_buffer_init(void);

#ifdef __cplusplus
}
#endif

#endif /* TL_XMIT_BUFFER_H_ */

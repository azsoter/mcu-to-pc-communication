/*
 * debug_reg.h
 *
 *  Created on: Oct 21, 2023
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2023-2024. All rights reserved.
 */

#ifndef DEBUG_REG_H_
#define DEBUG_REG_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

extern int set_debug_reg(unsigned int ix, uint32_t value);
extern uint32_t get_debug_reg(unsigned int ix);


#ifdef __cplusplus
}
#endif

#endif /* DEBUG_REG_H_ */

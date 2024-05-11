/*
 * random.h
 *
 *  Created on: Nov 13, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2022. All rights reserved.
 */

#ifndef RANDOM_H_
#define RANDOM_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

extern uint32_t random32(void);
extern int random_init(void);


#ifdef __cplusplus
}
#endif

#endif /* RANDOM_H_ */

/*
 * hires_time.h
 *
 *  Created on: Nov 8, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2023. All rights reserved.
 */

#ifndef HIRES_TIME_H_
#define HIRES_TIME_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

extern uint64_t HiresTime(void);
extern uint64_t HiresToMicroseconds(uint64_t ht);

// For practical reasons the integer part is supposed to count in one millisecond units.
#define HIRES_TIME_INT(HT)   ((uint32_t)((HT) >> 32))
#define HIRES_TIME_FRAC(HT)  (0xFFFFFFFFUL & (HT))

#ifdef __cplusplus
}
#endif

#endif /* HIRES_TIME_H_ */

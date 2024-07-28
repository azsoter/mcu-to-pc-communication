/*
 * calculate_crc.h
 *
 *  Created on: Sep 20, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
 */

#ifndef CALCULATE_CRC_H_
#define CALCULATE_CRC_H_

#ifdef __cplusplus
extern "C" {
#endif

extern uint32_t calculate_crc(const void *buffer, int byte_count);

extern uint32_t compute_crc(const unsigned char *bytes, int length);

extern int CalculateCrcInit(void);

#ifdef __cplusplus
}
#endif

#endif /* CALCULATE_CRC_H_ */

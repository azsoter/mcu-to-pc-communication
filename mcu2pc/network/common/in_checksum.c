/*
 * in_checksum.c
 *
 *  Created on: Jan 5, 2021
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2022. All rights reserved.
 */

#include <network_config.h>

#if defined(NETWORK_SOFTWARE_CHECKSUMS)
#include <network.h>

// https://tools.ietf.org/html/rfc1071

uint16_t in_checksum_acc(uint16_t acc, uint8_t *addr, uint16_t count)
{
    /* Compute Internet Checksum for "count" bytes
     *         beginning at location "addr".
     */
	uint32_t sum = acc;

	while(count > 1)
	{
		// This is the inner loop.
        sum += *(uint16_t *)addr;
        addr += 2;
        count -= 2;
	}

    // Add left-over byte, if any.
	if(count > 0)
	{
        sum += *addr;
	}

    // Fold 32-bit sum to 16 bits.
	while (sum>>16)
	{
		sum = (sum & 0xffff) + (sum >> 16);
	}

	return (uint16_t)~sum;
}

uint16_t in_checksum(uint8_t *addr, uint16_t count)
{
	return in_checksum_acc(0, addr, count);
}
#endif

/*
* calculate_crc.c
*
*  Created on: Sep 20, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2023.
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

#include <stdint.h>
#include <crc.h>
#include <os_sys.h>
#include <calculate_crc.h>

uint32_t compute_crc(const unsigned char *bytes, int length)
{
	const uint32_t polynomial = 0X04C11DB7; /* Polynomial for 32-bit.*/
    uint32_t crc = 0xFFFFFFFF; /* Initial CRC value for 32bit reversed. */
    int i;
    int ix;

    for (ix = 0; ix < length; ix++)
    {
    	uint8_t b = bytes[ix];
        crc ^= (uint32_t)(b << 24); /* move byte into MSB of 32bit CRC */

        for (i = 0; i < 8; i++)
        {
        	if (0 != (crc & 0x80000000)) /* test for MSB = bit 31 */
            {
                crc = (uint32_t)((crc << 1) ^ polynomial);
            }
            else
            {
            	crc <<= 1;
            }
         }
      }

      return ~crc;
}

#if !defined(CONFIG_USE_HW_CRC)
uint32_t calculate_crc(const void *buffer, int byte_count)
{
	return compute_crc(buffer, byte_count);
}

int CalculateCrcInit(void)
{
	return 0;
}
#endif

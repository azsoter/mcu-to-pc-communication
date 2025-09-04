/*
* md5.h
*
*  Created on: Oct 31, 2023
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2023-2025.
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

#ifndef MD5_H_
#define MD5_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

// Structure to store MD5's internal state during a digest calculation.
//
struct md5_state
{
    uint32_t M[16];
    uint32_t a0;
    uint32_t b0;
    uint32_t c0;
    uint32_t d0;
    uint32_t count;
    int8_t ix;
};
typedef struct md5_state md5_state_t;

// Initialize the MD5 internal machinery, call this first before each digest calculation.
//
extern void md5_start(md5_state_t *md5);

// Feed a single byte to the MD5 machinery to include in the digest.
//
extern void md5_add_byte(md5_state_t *md5, uint8_t b);

// Feed multiple bytes to the MD5 machinery to digest.
//
extern void md5_add_bytes(md5_state_t *md5, const uint8_t *buffer, unsigned int count);

// Finish the digest calculation.
// Do the final paddigng and run the calculations one more time.
//
extern void md5_finish(md5_state_t *md5);

// Retrieve the digest calculated.
// If should be called after md5_finish().
// The digest parameter must point to an area that is at least 16 bytes long.
// If returns the address of digest, but it is just 'syntactic sugar'.
extern uint8_t *md5_get_digest(md5_state_t *md5, uint8_t *digest);

// Utility function to calculate the digest of some data.
// If the entire data blob that needs to be digested is sitting in a buffer
// this function can calculate and return the MD5 digest for it, no need to manually call
// the steps.
extern uint8_t *md5_digest(uint8_t *digest, const uint8_t *data, unsigned int data_len);

// Utility function to calculate the MD5 digest of a null terminated string.
// It calls md5_digest().
//
extern uint8_t *md5_digest_str(uint8_t *digest, const char *str);

#ifdef __cplusplus
}
#endif

#endif /* MD5_H_ */

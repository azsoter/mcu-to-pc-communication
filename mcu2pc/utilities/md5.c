/*
* md5.c
*
*  Created on: Oct 31, 2023
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2023.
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

#include <md5.h>

#include <string.h>

// Based on the pseudocode in the Wikipedia article on MD5: https://en.wikipedia.org/wiki/MD5

static const uint8_t s[64] =
{
  7, 12, 17, 22,  7, 12, 17, 22,  7, 12, 17, 22,  7, 12, 17, 22,
  5,  9, 14, 20,  5,  9, 14, 20,  5,  9, 14, 20,  5,  9, 14, 20,
  4, 11, 16, 23,  4, 11, 16, 23,  4, 11, 16, 23,  4, 11, 16, 23,
  6, 10, 15, 21,  6, 10, 15, 21,  6, 10, 15, 21,  6, 10, 15, 21
};

static const uint32_t K[64] =
{
  0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee,
  0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
  0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
  0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
  0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa,
   0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
  0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed,
  0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
  0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
  0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
  0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05,
  0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
  0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039,
  0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
  0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
  0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
};


void md5_start(md5_state_t *md5)
{
    memset(md5, 0, sizeof(md5_state_t));
    md5->a0 = 0x67452301;
    md5->b0 = 0xefcdab89;
    md5->c0 = 0x98badcfe;
    md5->d0 = 0x10325476;
}

void md5_processing_step(md5_state_t *md5)
{
    int i;
    int rot;
    uint32_t A = md5->a0;
    uint32_t B = md5->b0;
    uint32_t C = md5->c0;
    uint32_t D = md5->d0;
    uint32_t F, g;

    for (i = 0; i < 64; i++)
    {
        if (15 >= i)
        {
            F = (B & C) | ((~B) & D);
            g = i;
        } else if (31 >= i)
        {
            F = (D & B) | ((~D) & C);
            g = (5 * i + 1) % 16;
        }
        else if (47 >= i)
        {
            F = B ^ C ^ D;
            g = (3 * i + 5) % 16;
        }
        else
        {
            F = C ^ (B | (~D));
            g = (7 * i) % 16;
        }

        F = F + A + K[i] + md5->M[g];  // M[g] must be a 32-bit block
        A = D;
        D = C;
        C = B;
        rot = s[i];
        B += ((F << rot) | (F >> (32 - rot)));
    }

    // Add this chunk's hash to result so far:
    md5->a0 += A;
    md5->b0 += B;
     md5->c0 += C;
    md5->d0 += D;
}

void md5_add_byte(md5_state_t *md5, uint8_t b)
{
    md5->count++;
    ((uint8_t *)(md5->M))[md5->ix++] = b;

    if (64 == md5->ix)
    {
       md5_processing_step(md5);
       md5->ix = 0;
    }
}

void md5_add_bytes(md5_state_t *md5, const uint8_t *buffer, unsigned int count)
{
    unsigned int i;
    for (i = 0; i < count; i++)
    {
        md5_add_byte(md5, buffer[i]);
    }
}

void md5_finish(md5_state_t *md5)
{
    uint32_t count = md5->count;
    uint8_t *M_bytes = (uint8_t *)(md5->M);

    md5_add_byte(md5, 0x80);

    while(56 != md5->ix)
    {
        md5_add_byte(md5, 0);
    }

    // Count has to be recorded in bit (i.e. number_of_bytes * 8).
    M_bytes[56] = (uint8_t)(0xFF & (count << 3));
    M_bytes[57] = (uint8_t)(0xFF & (count >> 5));
    M_bytes[58] = (uint8_t)(0xFF & (count >> 13));
    M_bytes[59] = (uint8_t)(0xFF & (count >> 21));
    M_bytes[60] = (uint8_t)(0xFF & (count >> 29));;
    M_bytes[61] = 0;
    M_bytes[62] = 0;
    M_bytes[63] = 0;
    md5_processing_step(md5);
    md5->ix = 0;
}

uint8_t *md5_get_digest(md5_state_t *md5, uint8_t *digest)
{
    uint32_t dw;

    dw = md5->a0;

    digest[0x00] = (uint8_t)(0xFF & dw);
    digest[0x01] = (uint8_t)(0xFF & (dw >> 8));
    digest[0x02] = (uint8_t)(0xFF & (dw >> 16));
    digest[0x03] = (uint8_t)(0xFF & (dw >> 24));

    dw = md5->b0;

    digest[0x04] = (uint8_t)(0xFF & dw);
    digest[0x05] = (uint8_t)(0xFF & (dw >> 8));
    digest[0x06] = (uint8_t)(0xFF & (dw >> 16));
    digest[0x07] = (uint8_t)(0xFF & (dw >> 24));

    dw = md5->c0;

    digest[0x08] = (uint8_t)(0xFF & dw);
    digest[0x09] = (uint8_t)(0xFF & (dw >> 8));
    digest[0x0A] = (uint8_t)(0xFF & (dw >> 16));
    digest[0x0B] = (uint8_t)(0xFF & (dw >> 24));

    dw = md5->d0;

    digest[0x0C] = (uint8_t)(0xFF & dw);
    digest[0x0D] = (uint8_t)(0xFF & (dw >> 8));
    digest[0x0E] = (uint8_t)(0xFF & (dw >> 16));
    digest[0x0F] = (uint8_t)(0xFF & (dw >> 24));

    return digest;
}

uint8_t *md5_digest(uint8_t *digest, const uint8_t *data, unsigned int data_len)
{
    md5_state_t md5;
    md5_start(&md5);
    md5_add_bytes(&md5, data, data_len);
    md5_finish(&md5);
    return md5_get_digest(&md5, digest);
}

uint8_t *md5_digest_str(uint8_t *digest, const char *str)
{
    return md5_digest(digest, (const uint8_t *)str, strlen(str));
}

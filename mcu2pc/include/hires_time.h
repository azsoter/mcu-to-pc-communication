/*
* hires_time.h
*
*  Created on: Nov 8, 2020
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2020-2025.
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

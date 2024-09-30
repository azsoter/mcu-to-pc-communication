/*
* buffer_utilities.h
*
*  Created on: Sep 28, 2024
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2024.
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

#ifndef BUFFER_UTILITIES_H_
#define BUFFER_UTILITIES_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <managed_buffers.h>

// Append a char to a managed buffer.
// Returns 1 on success, 0 if the buffer was full and -1 if mb is null.
//
extern int Buffer_AppendChar(buffer_header_t *mb, uint8_t  c);

// Append bytes to a managed buffer.
// Returns: The number of bytes copied or 0 if there is no space or -1 if a for invalid input (null pointers).
//
extern size_t Buffer_AppendBytes(buffer_header_t *mb, const uint8_t  *b, size_t length);

#ifdef __cplusplus
}
#endif

#endif /* BUFFER_UTILITIES_H_ */

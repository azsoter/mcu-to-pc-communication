/*
* buffer_utilities.c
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

#include <string.h>
#include <buffer_utilities.h>

// Append a char to a managed buffer.
// Returns 1 on success, 0 if the buffer was full and -1 if mb is null.
//
int Buffer_AppendChar(buffer_header_t *mb, uint8_t  c)
{

	if (0 == mb)
	{
		return -1;
	}

	if (mb->data_length >= mb->full_length)
	{
		return 0;
	}

	mb->data[mb->data_length++] = c;
	return 1;
}

// Append bytes to a managed buffer.
// Returns: The number of bytes copied or -1 if a for invalid input.
//
size_t Buffer_AppendBytes(buffer_header_t *mb, const uint8_t  *b, size_t length)
{
	size_t len;

	if ((0 == mb) || (0 == b))
	{
		return -1;
	}

	len = mb->full_length - mb->data_length;
	len =  (len > length) ? length : len;

	if (0 != len)
	{
		memcpy(&(mb->data[mb->data_length]), b, length);
		mb->data_length += length;
	}

	return len;
}

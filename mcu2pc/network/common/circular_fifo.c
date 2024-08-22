/*
* circular_fifo.c
*
*  Created on: Dec 12, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2022.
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

#include <os_sys.h>
#include <circular_fifo.h>

#define USE_SIMPLIFIED_IMPLEMENTATION

// Read_index points to the next valid byte to read.
// Write_index points to the next empty slot that can be written.
// If they are equal the buffer is empty.
// Maximum number of bytes that fitt into the bufer is size - 1 (otherwise full and empty would have the same indexes).

size_t circular_fifo_empty_space(const circular_fifo_t *fifo)
{
	size_t ri, wi;

	OS_SYS_ASSERT(0 != fifo);

	ri = fifo->read_index;
	wi = fifo->write_index;
	if (wi >= ri)
	{
		// ....RdddddddW....
		return (fifo->size - 1) - (wi - ri);
	}
	else
	{
		// ddddW.........Rdddd
		return (ri - wi) - 1;
	}
}

size_t circular_fifo_buffered_byte_count(const circular_fifo_t *fifo)
{
	return (fifo->size - 1) - circular_fifo_empty_space(fifo);
}

#if !defined(USE_SIMPLIFIED_IMPLEMENTATION)
// These are a bit 'aesthetically challenged' (too many decisions).
// The alternative implementation below is easier on the eyes, but perhaps harder to figure out why it works.
size_t circular_fifo_buffer_bytes(circular_fifo_t *fifo, const uint8_t *src, size_t count)
{
	size_t cnt;
	size_t buffered = 0;
	size_t ri, wi;
	OS_SYS_ASSERT(0 != fifo);
    OS_SYS_ASSERT(0 != src);
	OS_SYS_ASSERT(0 != fifo->buffer);

	if (0 == count)
	{
		return 0;
	}

	ri = fifo->read_index;
	wi = fifo->write_index;

	// ddddW.........Rdddd
    if (ri > wi)
    {
    	cnt = (ri - 1) - wi;

    	if (0 != cnt)
    	{
    		if (cnt > count)
    		{
    			cnt = count;
    		}
    		memcpy(&(fifo->buffer[wi]), src, cnt);
    		fifo->write_index = (wi + cnt) % fifo->size;
    	}
    	return cnt;
    }

    // ....RdddddddW....
    cnt = fifo->size - wi; // (size - 1) - wi + 1

    if (0 == ri)
    {
    	cnt -= 1;
    }

    if (cnt >= count)
    {
    	cnt = count;
    	memcpy(&(fifo->buffer[wi]), src, cnt);
    	fifo->write_index = (wi + cnt) % fifo->size;
    	return cnt;
    }
    else
    {
    	if (0 != cnt)
    	{
    		memcpy(&(fifo->buffer[wi]), src, cnt);
    		buffered = cnt;
    		count -=cnt;
    	}

    	if ((1 < ri) && (0 != count))
    	{
    		cnt = ri - 1;

    		if (cnt > count)
    		{
    			cnt = count;
    		}
    		memcpy(fifo->buffer, src + buffered, cnt);
    		buffered += cnt;
    	}
    	fifo->write_index = (wi + buffered) % fifo->size;
    	return buffered;
    }
}

size_t circular_fifo_retrieve_bytes(const circular_fifo_t *fifo, uint8_t *dst, size_t count)
{
	size_t cnt;
	size_t buffered = 0;
	size_t ri, wi;
	OS_SYS_ASSERT(0 != fifo);
    OS_SYS_ASSERT(0 != dst);
	OS_SYS_ASSERT(0 != fifo->buffer);

	if (0 == count)
	{
		return 0;
	}

	ri = fifo->read_index;
	wi = fifo->write_index;

	if (ri == wi)
	{
		return 0; // FIFO is empty, nothing to read.
	}

	// ....RdddddddW....
	if (ri < wi)
	{
	    cnt = wi - ri;
	    if (count < cnt)
	    {
	    	cnt = count;
	    }
	    memcpy(dst, &(fifo->buffer[ri]), cnt);
	    return cnt;
	}

	// ddddW.........Rdddd
	cnt = fifo->size - ri; // (size - 1) - ri + 1

	if (count <= cnt)
	{
		cnt = count;
		memcpy(dst, &(fifo->buffer[ri]), cnt);
		return cnt;
	}

	if (0 != cnt)
	{
		memcpy(dst, &(fifo->buffer[ri]), cnt);
		buffered = cnt;
		count -= cnt;
	}

	cnt = wi;

	if (0 != cnt)
	{
		if (cnt > count)
		{
			cnt = count;
		}
		memcpy(dst + buffered, fifo->buffer, cnt);
		buffered += cnt;
	}
	return buffered;
}
#else
// Add bytes to the FIFO.
size_t circular_fifo_buffer_bytes(circular_fifo_t *fifo, const uint8_t *src, size_t count)
{
	size_t cnt;
	size_t wi;
	size_t space;
	OS_SYS_ASSERT(0 != fifo);
    OS_SYS_ASSERT(0 != src);
	OS_SYS_ASSERT(0 != fifo->buffer);

	space = circular_fifo_empty_space(fifo);

	count = (count < space) ? count : space;

	if (0 == count)
	{
		return 0;
	}

	wi = fifo->write_index;

	if ((wi + count) <= (fifo->size - 1))
	{
		memcpy(&(fifo->buffer[wi]), src, count);
	}
	else
	{
		//cnt = (fifo->size - 1) - wi;
		cnt = fifo->size - wi;
		if (0 != cnt)
		{
			memcpy(&(fifo->buffer[wi]), src, cnt);
			src += cnt;
			cnt = count - cnt;
		}
		else
		{
			cnt = count;
		}

		if (0 != cnt)
		{
			memcpy(fifo->buffer, src, cnt);
		}
	}

   	fifo->write_index = (wi + count) % fifo->size;
    return count;
}

// Copy bytes out of the FIFO but leave the original in place.
size_t circular_fifo_retrieve_bytes(const circular_fifo_t *fifo, uint8_t *dst, size_t count)
{
	size_t cnt;
	size_t ri;
	size_t bytes;
	OS_SYS_ASSERT(0 != fifo);
    OS_SYS_ASSERT(0 != dst);
	OS_SYS_ASSERT(0 != fifo->buffer);

	bytes = circular_fifo_buffered_byte_count(fifo);

	count = (count < bytes) ? count : bytes;

	if (0 == count)
	{
		return 0;
	}

	ri = fifo->read_index;

	if ((ri + count) <= (fifo->size - 1))
	{
		memcpy(dst, &(fifo->buffer[ri]), count);
	}
	else
	{
		//cnt = (fifo->size - 1) - ri;
		cnt = fifo->size - ri;
		if (0 != cnt)
		{
			memcpy(dst, &(fifo->buffer[ri]), cnt);
			dst += cnt;
			cnt = count - cnt;
		}
		else
		{
			cnt = count;
		}

		if (0 != cnt)
		{
			memcpy(dst, fifo->buffer, cnt);
		}
	}

    return count;
}
#endif

// Remove bytes from the FIFO.
size_t circular_buffer_remove_bytes(circular_fifo_t *fifo, size_t count)
{
	OS_SYS_ASSERT(0 != fifo);

	if (0 == count)
	{
		return 0;
	}

	OS_SYS_ASSERT(circular_fifo_buffered_byte_count(fifo) >= count);

	fifo->read_index = (fifo->read_index + count) % fifo->size;
	return count;
}

// Copy bytes out of the FIFO and mark them removed.
size_t circular_fifo_unbuffer_bytes(circular_fifo_t *fifo, uint8_t *dst, size_t count)
{
	size_t cnt, cnt1;
	cnt  = circular_fifo_retrieve_bytes(fifo, dst, count);
	cnt1 = circular_buffer_remove_bytes(fifo, cnt);

	OS_SYS_ASSERT(cnt == cnt1);

	return cnt;
}

int initialize_circular_fifo(circular_fifo_t *fifo, uint8_t *buffer, size_t size)
{
	OS_SYS_ASSERT(0 != fifo);
	OS_SYS_ASSERT(0 != buffer);
	OS_SYS_ASSERT(0 != size);

	fifo->buffer = buffer;
	fifo->size = size;
	fifo->write_index = 0;
	fifo->read_index = 0;
	return 0;
}

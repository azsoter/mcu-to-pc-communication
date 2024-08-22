/*
* tcp_buffers_circular.c
*
*  Created on: Dec 18, 2020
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

#include <tcp.h>
#include <tcp_internals.h>
#include <string.h>
#include <printing.h>

#if defined(TCP_USE_CIRCULAR_BUFFERS)

OS_SYS_Queue TcpCircularBuffersQueue;
DATA_ALIGN4(uint8_t tcp_circular_buffers[NUMBER_OF_TCP_CIRCULAR_BUFFERS][TCP_CIRCULAR_BUFFER_SIZE]);
DATA_ALIGN4(void *tcp_circular_buffer_pool[NUMBER_OF_TCP_CIRCULAR_BUFFERS]);

void tcp_cleanup_connection_structure(tcp_connection_t *con)
{
	OS_SYS_ASSERT(0 != con);

	if (0 != con->input_buffer.buffer)
	{
		OS_SYS_ENQUEUE(TcpCircularBuffersQueue, con->input_buffer.buffer, OS_SYS_TIMEOUT_FOREVER);
	}

	if (0 != con->output_buffer.buffer)
	{
		OS_SYS_ENQUEUE(TcpCircularBuffersQueue, con->output_buffer.buffer, OS_SYS_TIMEOUT_FOREVER);
	}

	memset(con, 0, sizeof(tcp_connection_t));
	con->state = TCP_STATE_CLOSED;
}

int tcp_allocate_buffers(tcp_connection_t *con)
{
	int res;
	void *buff;

	OS_SYS_ASSERT(0 != con);

	if (0 == con->input_buffer.buffer)
	{
		res = OS_SYS_DEQUEUE(TcpCircularBuffersQueue, &buff, OS_SYS_TIMEOUT_NO_WAIT);
		if (OS_SYS_RESULT_OK == res)
		{
			initialize_circular_fifo(&(con->input_buffer), buff, TCP_CIRCULAR_BUFFER_SIZE);
		}
	}

	if (0 == con->output_buffer.buffer)
	{
		res = OS_SYS_DEQUEUE(TcpCircularBuffersQueue, &buff, OS_SYS_TIMEOUT_NO_WAIT);
		if (OS_SYS_RESULT_OK == res)
		{
			initialize_circular_fifo(&(con->output_buffer), buff, TCP_CIRCULAR_BUFFER_SIZE);
		}
	}

	return ((0 != con->input_buffer.buffer) && (0 != con->output_buffer.buffer)) ? 0 : -1;
}

// Place incoming payload into the input buffer.
int tcp_buffer_incoming_data(tcp_connection_t *con, const uint8_t *payload, int length)
{
    int cnt;

    OS_SYS_ASSERT(0 != con);
    OS_SYS_ASSERT(0 != con->input_buffer.buffer);

    if (0 == length)
    {
    	return 0;
    }

    cnt = circular_fifo_buffer_bytes(&(con->input_buffer), payload, length);
    // PRINTF("%s(,,%d) cnt = %d\r\n", __FUNCTION__, length, cnt);
	con->input_bytes_in_buffer += cnt;
	con->statistics_all_received += cnt;
	OS_SYS_ASSERT(con->input_bytes_in_buffer == circular_fifo_buffered_byte_count(&(con->input_buffer)));
	return cnt;
}

// Read data from the input buffer to a user buffer.
int tcp_read_incoming_data(tcp_connection_t *con, uint8_t *destination, int length)
{
	int cnt;

    OS_SYS_ASSERT(0 != con);
    OS_SYS_ASSERT(0 != con->input_buffer.buffer);

    if (0 == length)
    {
    	return 0;
    }

    cnt = circular_fifo_unbuffer_bytes(&(con->input_buffer), destination, length);

    OS_SYS_ASSERT(cnt <= con->input_bytes_in_buffer);

    con->input_bytes_in_buffer -= cnt;
    return cnt;
}

int tcp_buffer_outgoing_data(tcp_connection_t *con, const uint8_t *data, int length)
{
    int cnt;
    OS_SYS_ASSERT(0 != con);
    OS_SYS_ASSERT(0 != con->output_buffer.buffer);
    cnt = circular_fifo_buffer_bytes(&(con->output_buffer), data, length);
	con->output_bytes_in_buffer += cnt;

#if defined(NETWORK_VERBOSE)
	if ((con->output_bytes_in_buffer >= (TCP_CIRCULAR_BUFFER_SIZE)) || (con->output_bytes_in_buffer != circular_fifo_buffered_byte_count(&(con->output_buffer))))
	{
		PRINTF("%s(,,%d) cnt = %d output_bytes_in_buffer = %u\r\n", __FUNCTION__, length, cnt, con->output_bytes_in_buffer);
		PRINTF("ri = %u wi = %u\r\n", con->output_buffer.write_index, con->output_buffer.read_index);
	}
#endif

	OS_SYS_ASSERT(con->output_bytes_in_buffer < (TCP_CIRCULAR_BUFFER_SIZE));
	OS_SYS_ASSERT(con->output_bytes_in_buffer == circular_fifo_buffered_byte_count(&(con->output_buffer)));

	return cnt;
}

int tcp_retrieve_outgoing_data(tcp_connection_t *con, uint8_t *destination, int length)
{
	int cnt;

    OS_SYS_ASSERT(0 != con);
    OS_SYS_ASSERT(0 != con->output_buffer.buffer);

    if (0 == length)
    {
    	return 0;
    }

    cnt = circular_fifo_retrieve_bytes(&(con->output_buffer), destination, length);

    OS_SYS_ASSERT(cnt <= circular_fifo_buffered_byte_count(&(con->output_buffer)));

    con->bytes_awaiting_ack = cnt;
    return cnt;
}

int tcp_consume_outgoing_data(tcp_connection_t *con, int length)
{
	int cnt;

	OS_SYS_ASSERT(0 != con);
	OS_SYS_ASSERT(0 != con->output_buffer.buffer);

	if (length > con->bytes_awaiting_ack)
	{
		PRINTF("%s(,length = %d), con->bytes_awaiting_ack = %u\r\n", __FUNCTION__,length, con->bytes_awaiting_ack);
	}

	OS_SYS_ASSERT(length <= con->bytes_awaiting_ack);

	if (0 == length)
	{
	   return 0;
	}

	cnt = circular_buffer_remove_bytes(&(con->output_buffer), length);

	con->output_bytes_in_buffer -= cnt;
	con->statistics_all_transmitted += cnt;

	OS_SYS_ASSERT(cnt <= con->bytes_awaiting_ack);

	con->bytes_awaiting_ack -= cnt;

	OS_SYS_ASSERT(con->output_bytes_in_buffer == circular_fifo_buffered_byte_count(&(con->output_buffer)));

	return cnt;
}

// ------------------------------------------------------------------------------------------
// Get a reasonable window size that we can buffer.
// For now keep it no larger than the MSS, but this may change in the future.
uint16_t tcp_get_window_size(tcp_connection_t *con)
{
	int space;
	uint16_t win;

	OS_SYS_ASSERT(0 != con);

	if (0 == con->input_buffer.buffer)
	{
		// There is no buffer.
		if ((TCP_STATE_LISTEN == con->state) || (TCP_STATE_SYN_RECEIVED == con->state) || (TCP_STATE_SYN_SENT == con->state))
		{
			// We have not allocated input buffers yet.
			// Just return something usable as window size while we establish a connection.
			return con->mss;
		}
		// We really should have a buffer by now.
		return 0; // No idea what is appropriate, we have no buffer.
	}

	space = circular_fifo_empty_space(&(con->input_buffer));
	win = (uint16_t)((space > con->mss) ? con->mss : space);
	return win;
}

int tcp_is_writable(const tcp_connection_t *con)
{
	int space;

	OS_SYS_ASSERT(0 != con);

	if (0 == con->output_buffer.buffer)
	{
		return 0;
	}

	space = circular_fifo_empty_space(&(con->output_buffer));
    // PRINTF("%s() space = %d\r\n", __FUNCTION__, space);
	return (0 < space);
}

int tcp_buffers_init(void)
{
	int i;
	OS_SYS_CREATE_QUEUE(TcpCircularBuffersQueue, tcp_circular_buffer_pool, NUMBER_OF_TCP_CIRCULAR_BUFFERS);
	for (i = 0; i < NUMBER_OF_TCP_CIRCULAR_BUFFERS; i++)
	{
		OS_SYS_ENQUEUE(TcpCircularBuffersQueue, &tcp_circular_buffers[i], OS_SYS_TIMEOUT_NO_WAIT);
	}
	return 0;
}
#endif

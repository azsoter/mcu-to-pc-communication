/*
* tcp_buffers_managed.c
*
*  Created on: Dec 17, 2020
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
#include <printing.h>

#if defined(TCP_USE_MANAGED_BUFFERS)
void tcp_cleanup_connection_structure(tcp_connection_t *con)
{
	int i;

	OS_SYS_ASSERT(0 != con);

	for (i = 0; i < NUMBER_OF_TCP_INPUT_BUFFERS; i++)
	{
		if (0 != con->input_buffers[i])
		{
			ReleasePooledBuffer(con->input_buffers[i], OS_SYS_TIMEOUT_FOREVER);
		}
	}

	for (i = 0; i < NUMBER_OF_TCP_OUTPUT_BUFFERS; i++)
	{
		if (0 != con->output_buffers[i])
		{
			ReleasePooledBuffer(con->output_buffers[i], OS_SYS_TIMEOUT_FOREVER);
		}
	}

	memset(con, 0, sizeof(tcp_connection_t));
	con->state = TCP_STATE_CLOSED;
}

int tcp_allocate_buffers(tcp_connection_t *con)
{
	int i;
	int f = 1;

	for (i = 0; f && (i < NUMBER_OF_TCP_INPUT_BUFFERS); i++)
	{
		if (0 == con->input_buffers[i])
		{
			con->input_buffers[i] = GetPooledBuffer(OS_SYS_TIMEOUT_NO_WAIT);

			if (0 == con->input_buffers[i])
			{
				f = 0;
			}
			else
			{
				con->input_buffers[i]->busy = 0;
			}
		}
	}

	for (i = 0; f && (i < NUMBER_OF_TCP_OUTPUT_BUFFERS); i++)
	{
		if (0 == con->output_buffers[i])
		{
			con->output_buffers[i] = GetPooledBuffer(OS_SYS_TIMEOUT_NO_WAIT);

			if (0 == con->output_buffers[i])
			{
				f = 0;

			}
			else
			{
				con->output_buffers[i]->busy = 0;
			}
		}
	}

	if (!f)
	{
		// There weren't enough buffers.
		// Return failure.
		return -1;
	}

	return 0;
}

// Place incoming payload into the input buffer.
int tcp_buffer_incoming_data(tcp_connection_t *con, const uint8_t *payload, int length)
{
	int remaining = length;
	const uint8_t *start = payload;
	uint8_t buffer_index = con->write_input_buffer_index;
	buffer_header_t *bh;
	uint8_t *data_end;
	uint8_t *buffer_end;
	int cnt;

	if (0 == length)
	{
		return 0;
	}

	OS_SYS_ASSERT(buffer_index < NUMBER_OF_TCP_INPUT_BUFFERS);

    do {
		con->write_input_buffer_index = buffer_index;
    	bh = con->input_buffers[buffer_index];
    	buffer_end = bh->buffer + bh->full_length;
    	data_end = bh->data + bh->data_length;

    	if (data_end < buffer_end)
    	{
    		// There is space in this buffer, so move some data to it.
    		cnt = tcp_copy_data(data_end, start,  buffer_end - data_end, remaining);
    		remaining -= cnt;
    		start += cnt;
    		bh->data_length += cnt;
    		con->input_bytes_in_buffer += cnt;
    		con->statistics_all_received += cnt;
    		bh->busy = 1;

    		if (0 == remaining)
    		{
    			return length;
    		}
    	}

    	buffer_index = (buffer_index + 1) % NUMBER_OF_TCP_INPUT_BUFFERS;
    } while (!con->input_buffers[buffer_index]->busy);

    return length - remaining;
}

// Read data from the input buffer to a user buffer.
int tcp_read_incoming_data(tcp_connection_t *con, uint8_t *destination, int length)
{
	int remaining = length;
	uint8_t *start = destination;
	uint8_t buffer_index = con->read_input_buffer_index;
	buffer_header_t *bh;
	int cnt;

	OS_SYS_ASSERT(length >= 0);

	if (0 == length)
	{
		return 0;
	}

	OS_SYS_ASSERT(buffer_index < NUMBER_OF_TCP_INPUT_BUFFERS);

	do {
		bh = con->input_buffers[buffer_index];

		OS_SYS_ASSERT(0 != bh);

		if (bh->data_length > 0)
		{
			// There is data in the buffer.
			cnt = tcp_copy_data(start, bh->data, bh->data_length, remaining);
#if 0
			if (cnt > remaining)
			{
				PRINTF("TCP INTERNAL ERROR in %s cnt = %d data_length = %u, remaining = %d\r\n", __FUNCTION__, cnt, bh->data_length, remaining);
			}
#endif
			remaining -= cnt;
			start += cnt;
			bh->data_length -= cnt;
			bh->data += cnt;
			con->input_bytes_in_buffer -= cnt;
		}

		if (0 == bh->data_length)
		{
			ResetBuffer(bh);
			buffer_index = (buffer_index + 1) % NUMBER_OF_TCP_INPUT_BUFFERS;
			if (con->input_buffers[buffer_index]->busy)
			{
				con->read_input_buffer_index = buffer_index;
			}
		}

		if (0 == remaining)
		{
			return length;
		}

	} while(con->input_buffers[buffer_index]->busy);
#if 0
	if (length < remaining)
	{
		PRINTF("TCP INTERNAL ERROR in %s length = %d, remaining = %d\r\n", __FUNCTION__, length, remaining);
	}
#endif
	return length - remaining;
}

// ------------------------------------------------------------------------------------------
// Place outgoing data into the output buffer.
int tcp_buffer_outgoing_data(tcp_connection_t *con, const uint8_t *data, int length)
{
	int remaining = length;
	const uint8_t *start = data;
	uint8_t buffer_index = con->write_output_buffer_index;
	buffer_header_t *bh;
	uint8_t *data_end;
	uint8_t *buffer_end;
	int cnt;

	if (0 == length)
	{
		return 0;
	}

	OS_SYS_ASSERT(buffer_index < NUMBER_OF_TCP_OUTPUT_BUFFERS);

    do {
		con->write_output_buffer_index = buffer_index;
    	bh = con->output_buffers[buffer_index];

		OS_SYS_ASSERT(0 != bh);

    	buffer_end = bh->buffer + bh->full_length;
    	data_end = bh->data + bh->data_length;

    	if (data_end < buffer_end)
    	{
    		// There is space in this buffer, so move some data to it.
    		cnt = tcp_copy_data(data_end, start,  buffer_end - data_end, remaining);
    		remaining -= cnt;
    		start += cnt;
    		bh->data_length += cnt;
    		con->output_bytes_in_buffer += cnt;

#if defined(NETWORK_VERBOSE)
    		if (0 != (network_verbose & NETWORK_VERBOSE_TCP_OUTPUT))
    		{
    			PUTS("tcp_buffer_outgoing_data()\r\n");
    			HEXDUMP(bh->data, bh->data_length);
    		}
#endif
    		bh->busy = 1;

    		if (0 == remaining)
    		{
    			return length;
    		}
    	}

    	buffer_index = (buffer_index + 1) % NUMBER_OF_TCP_OUTPUT_BUFFERS;
    } while (!con->output_buffers[buffer_index]->busy);

    return length - remaining;
}

// Get some outgoing data so that we can transmit it.
// For the time being restrict it to the contents of one buffer and only progress to the next one once the data has
// been acknowledged by the recipient.
int tcp_retrieve_outgoing_data(tcp_connection_t *con, uint8_t *destination, int length)
{
	int remaining = length;
	uint8_t *start = destination;
	uint8_t buffer_index = con->read_output_buffer_index;
	buffer_header_t *bh;

	int cnt;

	if (0 == length)
	{
		return 0;
	}

	OS_SYS_ASSERT(buffer_index < NUMBER_OF_TCP_OUTPUT_BUFFERS);

	bh = con->output_buffers[buffer_index];

	OS_SYS_ASSERT(0 != bh);

	if (bh->data_length > 0)
	{
		// There is data in the buffer.
		cnt = tcp_copy_data(start, bh->data, bh->data_length, remaining);
#if defined(NETWORK_VERBOSE)
		if (0 != (network_verbose & NETWORK_VERBOSE_TCP_OUTPUT))
		{
			PUTS("tcp_retrieve_outgoing_data()\r\n");
			HEXDUMP(bh->data, bh->data_length);
			PUTS("Copied:\r\n");
			HEXDUMP(start, cnt);
		}
#endif
		remaining -= cnt;
		start += cnt;
		con->bytes_awaiting_ack = cnt;
	}

	return length - remaining;
}

// Adjust internal pointers after outgoing data has been acknowledged.
int tcp_consume_outgoing_data(tcp_connection_t *con, int length)
{
	int remaining = length;
	uint8_t buffer_index = con->read_output_buffer_index;
	buffer_header_t *bh;
	int cnt;

	if (0 == length)
	{
		return 0;
	}

	OS_SYS_ASSERT(buffer_index < NUMBER_OF_TCP_OUTPUT_BUFFERS);

	do {
		bh = con->output_buffers[buffer_index];

		OS_SYS_ASSERT(0 != bh);

		if (bh->data_length > 0)
		{
			// There is data in the buffer.
			cnt = (bh->data_length <= remaining) ? bh->data_length : remaining;
			remaining -= cnt;
			bh->data_length -= cnt;
			bh->data += cnt;
			con->output_bytes_in_buffer -= cnt;
			con->statistics_all_transmitted += cnt;
			con->bytes_awaiting_ack -= cnt;
		}

		if (0 == bh->data_length)
		{
			ResetBuffer(bh);
			buffer_index = (buffer_index + 1) % NUMBER_OF_TCP_OUTPUT_BUFFERS;
			if (con->output_buffers[buffer_index]->busy)
			{
				con->read_output_buffer_index = buffer_index;
			}
		}

		if (0 == remaining)
		{
			return length;
		}

	} while(con->output_buffers[buffer_index]->busy);

	return length - remaining;
}
// ------------------------------------------------------------------------------------------
// Get a reasonable window size that we can buffer.
// For now keep it no larger than the MSS, but this may change in the future.
uint16_t tcp_get_window_size(tcp_connection_t *con)
{
	int i;
	uint32_t empty_space = 0;
	uint16_t win;
	buffer_header_t *bh;

	for (i = 0; i < NUMBER_OF_TCP_INPUT_BUFFERS; i++)
	{
		if (0 == con->input_buffers[i])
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

		if (!con->input_buffers[i]->busy)
		{
			// There is at least one buffer that is completely empty.
			return con->mss;
		}
		else
		{
			if (i == con->write_input_buffer_index)
			{
				bh = con->input_buffers[i];
				// Calculate the empty space in the current input buffer.
				//empty_space = con->input_buffers[i]->full_length - con->input_buffers[i]->data_length;
				empty_space = (bh->buffer + bh->full_length) - (bh->data + bh->data_length);
			}
		}
	}

	// Return the size of the empty space (or MSS for now, perhaps rewrite this function later).
	win = (uint16_t)((empty_space > con->mss) ? con->mss : empty_space);
	con->zero_window = (0 == win) ? 1:0;
	return win;
}

int tcp_is_writable(const tcp_connection_t *con)
{
	int i, res;
	const buffer_header_t *bh;
	OS_SYS_DECLARE_CRITICAL_STATE();

	if (!con->in_use)
	{
		return 0; // Not a valid connection / socket.
	}

	if ((TCP_STATE_ESTABLISHED != con->state) && (TCP_STATE_CLOSE_WAIT != con->state))
	{
		return 0; // We cannot write in any other state.
	}

	for (i = 0; i < NUMBER_OF_TCP_OUTPUT_BUFFERS; i++)
	{
		bh = con->output_buffers[i];
		if (0 != bh)
		{
			if (!bh->busy)
			{
				return 1; // An empty buffer means there is space to buffer more data.
			}
			else
			{
				res = 0;
				OS_SYS_CRITICAL_ENTER();
				if (i == con->write_output_buffer_index)
				{
					if ((bh->buffer + bh->full_length) > (bh->data + bh->data_length))
					{
						res = 1; // There is space in the buffer currently being written.
					}
				}
				OS_SYS_CRITICAL_EXIT();

				if (res)
				{
					return 1;
				}
			}
		}
	}

	return 0;
}

int tcp_buffers_init(void)
{
	return 0;
}

#endif

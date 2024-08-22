/*
* serial.c
*
*  Created on: Aug 27, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2024.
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
#include <usart.h>
#include <os_sys.h>
#include <serial.h>
#include <stm32/stm32_serial.h>

unsigned char serial_getchar(Serial_t *s)
{
	unsigned char c;
	int done = 0;

	OS_SYS_ASSERT(0 != s);

	while (!done)
	{
		if (s->head == s->tail)
		{
			OS_SYS_GETSEMAPHORE(s->inputEvent, OS_SYS_TIMEOUT_FOREVER); // Wait for something to come in.
		}
		else
		{
			OS_SYS_RESETSEMAPHORE(s->inputEvent); // If we see bytes in the buffer the count in this semaphore does not matter, reset it.
			c = s->buffer[s->tail];
			s->tail = (s->tail + 1) % s->capacity;
			done = 1;
		}
	}
    return c;
}

// This function is called from an interrupt handler.
void Serial_ReceiveByte(UART_HandleTypeDef *h, Serial_t *s)
{
	uint16_t rdr_reg = READ_REG (h->Instance->RDR);
	uint16_t head = (s->head + 1) % (s->capacity);

	s->rx_count++;

	if (head != s->tail)
	{
		s->buffer[s->head] = (unsigned char)(0x00FF & rdr_reg);
		s->head = head;
		OS_SYS_POSTSEMAPHORE(s->inputEvent); // Signal that a byte has come in.
	}
	else
	{
		s->rx_overruns++;
	}
}
// ----------------------------------------------------------------
int serial_putchar_with_timeout(Serial_t *s, unsigned char c, OS_SYS_Time timeout)
{
	OS_SYS_Time start = OS_SYS_GET_TIME_TICKS();
	OS_SYS_Time now;

	int res;

	OS_SYS_ASSERT(0 != s);

	OS_SYS_RESETSEMAPHORE(s->outputEvent);

	while (0 == (((UART_HandleTypeDef *)(s->device))->Instance->ISR & UART_FLAG_TXE))
	{
		if (OS_SYS_TIMEOUT_NO_WAIT != timeout)
		{
			now = OS_SYS_GET_TIME_TICKS();
			if ((now - start) > timeout)
			{
				return -1;
			}
		}
		SET_BIT(((UART_HandleTypeDef *)(s->device))->Instance->CR1, USART_CR1_TXEIE);
		res = OS_SYS_GETSEMAPHORE(s->outputEvent, timeout);
		if (OS_SYS_RESULT_OK != res)
		{
			return -1;
		}
	}
	((UART_HandleTypeDef *)(s->device))->Instance->TDR = c;
	s->tx_count++;
	return 0;
}
// -------------------------------------------
void serial_putchar(Serial_t *s, unsigned char c)
{
	OS_SYS_ASSERT(0 != s);

	OS_SYS_RESETSEMAPHORE(s->outputEvent);

	while (0 == (((UART_HandleTypeDef *)(s->device))->Instance->ISR & UART_FLAG_TXE))
	{
		SET_BIT(((UART_HandleTypeDef *)(s->device))->Instance->CR1, USART_CR1_TXEIE);
		OS_SYS_GETSEMAPHORE(s->outputEvent, OS_SYS_TIMEOUT_FOREVER);
	}
	((UART_HandleTypeDef *)(s->device))->Instance->TDR = c;
	s->tx_count++;
}

void serial_send(Serial_t *s, const unsigned char *buffer, uint16_t count)
{
	int i;

	OS_SYS_ASSERT((0 != s) && (0 != buffer));

	for (i = 0; i < count; i++)
	{
		serial_putchar(s, buffer[i]);
	}
}

void serial_puts(Serial_t *s, const char *txt)
{
	unsigned char c;

	OS_SYS_ASSERT(0 != s);

	if (0 == txt)
	{
		return;
	}

	for (c = (unsigned char)(*txt); 0 != c; txt++)
	{
		serial_putchar(s, c);
	}
}

// This function is called from an interrupt handler.
void Serial_SignalTransmit(UART_HandleTypeDef *h, Serial_t *s)
{
	CLEAR_BIT(h->Instance->CR1, USART_CR1_TXEIE);
	OS_SYS_POSTSEMAPHORE(s->outputEvent); // Signal that transmitting the byte has finished.
}
// ------------------------------------------------------------------
void SerialDevInit(Serial_t *s, UART_HandleTypeDef *h, unsigned char *buffer, uint16_t capacity, Handler_t inputHandler, Handler_t outputHandler)
{
	s->head = 0;
	s->tail = 0;
	s->buffer = buffer;
	s->capacity = capacity;
	s->rx_count = 0;
	s->tx_count = 0;
	s->rx_overruns = 0;
	OS_SYS_CREATESEMAPHORE(s->inputEvent, 0);
	OS_SYS_CREATESEMAPHORE(s->outputEvent, 0);
	s->device = h;
	h->RxISR = inputHandler;
	h->TxISR = outputHandler;

	// Enable the UART Error Interrupt.
	SET_BIT(h->Instance->CR3, USART_CR3_EIE);

    // Enable interrupts when there is an incoming byte or a parity error.
	SET_BIT(h->Instance->CR1, USART_CR1_PEIE | USART_CR1_RXNEIE);
}
// ------------------------------------------------------------------
int Serial_Init(void)
{
	return 0;
}

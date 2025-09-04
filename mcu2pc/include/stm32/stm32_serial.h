/*
* stm32_serial.h
*
*  Created on: May 12, 2024
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2024-2025.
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

#ifndef STM32_SERIAL_H_
#define STM32_SERIAL_H_


#ifdef __cplusplus
extern "C" {
#endif

#include <serial.h>

typedef void (*Handler_t)(UART_HandleTypeDef *);

extern void Serial_SignalTransmit(UART_HandleTypeDef *h, Serial_t *s);
extern void Serial_ReceiveByte(UART_HandleTypeDef *h, Serial_t *s);
extern void SerialDevInit(Serial_t *s, UART_HandleTypeDef *h, unsigned char *buffer, uint16_t capacity, Handler_t inputHandler, Handler_t outputHandler);

#ifdef __cplusplus
}
#endif

#endif /* STM32_SERIAL_H_ */

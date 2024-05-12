/*
 * stm32_serial.h
 *
 *  Created on: May 12, 2024
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2024. All rights reserved.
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

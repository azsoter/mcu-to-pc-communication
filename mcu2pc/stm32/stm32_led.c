/*
 * led.c
 *
 *  Created on: Jan 25, 2021
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2022. All rights reserved.
 */

#include <main.h>
#include <led.h>

// Return value: 1: LED on, 0: LED off, -1: Wrong LED
int led_status(unsigned int index)
{
	switch(index)
	{
	case 1:
		return HAL_GPIO_ReadPin(LD1_GPIO_Port, LD1_Pin);
	case 2:
		return HAL_GPIO_ReadPin(LD2_GPIO_Port, LD2_Pin);;
	case 3:
		return HAL_GPIO_ReadPin(LD3_GPIO_Port, LD3_Pin);
	}
	return -1;
}

// Return value: 0: OK, -1: Wrong LED
int led_control(unsigned int index, int status)
{
	switch(index)
	{
	case 1:
		HAL_GPIO_WritePin(LD1_GPIO_Port, LD1_Pin, status ? GPIO_PIN_SET : GPIO_PIN_RESET);
		return 0;
	case 2:
		HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, status ? GPIO_PIN_SET : GPIO_PIN_RESET);
		return 0;
	case 3:
		HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, status ? GPIO_PIN_SET : GPIO_PIN_RESET);
		return 0;
	}
	return -1;
}

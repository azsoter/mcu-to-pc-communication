/*
* led.c
*
*  Created on: Jan 25, 2021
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

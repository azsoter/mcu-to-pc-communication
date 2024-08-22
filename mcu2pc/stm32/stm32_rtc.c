/*
* stm32_rtc.c
*
*  Created on: Nov 12, 2023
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

#include <os_sys.h>

#if defined(INCLUDE_RTC)

#include <time.h>
#include <rtc.h>
#include <system_time.h>
#include <printing.h>

OS_SYS_Semaphore RtcLock;

// Get the time from the RTC and return it in system_time_t format.
// This function returns -1 upon failure.
// -1 is a valid system_time / Unix time, but not a valid current time since it is in 1970,
// so it is OK to return -1 to indicate an error here.
//
system_time_t get_rtc_time(void)
{
	system_time_t result;
	HAL_StatusTypeDef st1, st2;
	uint32_t fractional = 0;
	RTC_TimeTypeDef sTime;
	RTC_DateTypeDef sDate;
	struct tm st = { 0 };

	OS_SYS_GETSEMAPHORE(RtcLock, OS_SYS_TIMEOUT_FOREVER);
		st1 = HAL_RTC_GetTime(&hrtc, &sTime, RTC_FORMAT_BIN);
		st2 = HAL_RTC_GetDate(&hrtc, &sDate, RTC_FORMAT_BIN);
	OS_SYS_POSTSEMAPHORE(RtcLock);

	if ((HAL_OK != st1) || (HAL_OK != st2))
	{
		PUTS("Failed to read RTC.\r\n");
		return -1;
	}

	st.tm_hour = sTime.Hours;
	st.tm_min = sTime.Minutes;
	st.tm_sec = sTime.Seconds;
	st.tm_year = 100 + sDate.Year; // sDate.Year is 0..99, we are in 20xx and tm_year counts from 1900.
	st.tm_mon = sDate.Month - 1;
	st.tm_mday = sDate.Date;

	// System time has millisecond resolution, but we Unix time is in seconds, hence the multiply by 1000 part.
	result = ((system_time_t)1000) * mktime(&st);

	// This should always be true, since we currently don't do shifting.
	if (sTime.SubSeconds < sTime.SecondFraction)
	{
		// Calculate the fractional part in milliseconds.
		fractional = (1000 * (sTime.SecondFraction - sTime.SubSeconds)) / (sTime.SecondFraction + 1);

		// PRINTF("%s: Fractional Seconds 0.%03u\r\n",__FUNCTION__, fractional);

		result += fractional;
	}
	PRINTF("%s Y=%02u M=%02u D=%02u %02u:%02u:%02u.%03u\r\n",__FUNCTION__,
			sDate.Year, sDate.Month, sDate.Date, sTime.Hours, sTime.Minutes, sTime.Seconds, fractional);
	return result;
}

// Set the time on the RTC.
// This function returns 0 on success and -1 on error.
//
int set_rtc_time(system_time_t t)
{
	HAL_StatusTypeDef status;
	RTC_TimeTypeDef sTime = { 0 };
	RTC_DateTypeDef sDate = { 0 };
	struct tm st;
	time_t unix_time;

	unix_time = (time_t)(t / 1000);
	gmtime_r(&unix_time, &st);

	sTime.Hours = st.tm_hour;
	sTime.Minutes = st.tm_min;
	sTime.Seconds = st.tm_sec;
	sTime.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
	sTime.StoreOperation = RTC_STOREOPERATION_RESET;

	sDate.Year = st.tm_year - 100; // Year is 0..99, tm_year counts from 1900, so for 20xx we need to subtract 100.
	sDate.Month = st.tm_mon + 1;
	sDate.Date = st.tm_mday;

	OS_SYS_GETSEMAPHORE(RtcLock, OS_SYS_TIMEOUT_FOREVER);
		HAL_PWR_EnableBkUpAccess();
		status = HAL_RTC_SetTime(&hrtc, &sTime, RTC_FORMAT_BIN);
		if (HAL_OK == status)
		{
			status = HAL_RTC_SetDate(&hrtc, &sDate, RTC_FORMAT_BIN);
		}
		HAL_PWR_DisableBkUpAccess();
	OS_SYS_POSTSEMAPHORE(RtcLock);

	if (HAL_OK != status)
	{

		PUTS("Failed to set time and date on the RTC.\r\n");
		return -1;
	}

	return 0;
}

// #define RTC_CALR_CALP_Msk              (0x1UL << RTC_CALR_CALP_Pos)             /*!< 0x00008000 */
// #define RTC_CALR_CALP                  RTC_CALR_CALP_Msk

// #define RTC_CALR_CALM_Msk              (0x1FFUL << RTC_CALR_CALM_Pos)           /*!< 0x000001FF */
// #define RTC_CALR_CALM                  RTC_CALR_CALM_Msk

static system_time_t rtc_time0 = 0;
static system_time_t sys_time0 = 0;

void rtc_calibration_step(void)
{
	HAL_StatusTypeDef status;
	uint32_t plus = RTC_SMOOTHCALIB_PLUSPULSES_RESET;
	uint32_t minus = 0;
	uint32_t calr;
	system_time_t sys_time;
	system_time_t rtc_time;
	system_time_t diff;

	// These may not be sampled at the same time if e.g. the thread running this code is preempted.
	sys_time = get_system_time();
	rtc_time = get_rtc_time();

	if ((0 == rtc_time0) && (0 == sys_time0))
	{
		rtc_time0 = rtc_time;
		sys_time0 = sys_time;
		return;
	}

	diff = rtc_time - rtc_time0;
	rtc_time0 = rtc_time;
	rtc_time = diff;

	diff = sys_time - sys_time0;
	sys_time0 = sys_time;
	sys_time = diff;

	calr = hrtc.Instance->CALR;
	plus = (calr & RTC_CALR_CALP_Msk);
	minus = (calr & RTC_CALR_CALM_Msk);

	PRINTF(">%s: diff = %d calr = 0x%08x plus = %u minus = %u pulses = %d\r\n", __FUNCTION__,  (uint32_t)(rtc_time - sys_time),  calr, plus, minus, (512 * ((0 == plus) ? 0 : 1)) - minus);

	if (rtc_time > sys_time)
	{
		if (minus < 511)
		{
			minus++;
		} else if (RTC_SMOOTHCALIB_PLUSPULSES_RESET != plus)
		{
			plus = RTC_SMOOTHCALIB_PLUSPULSES_RESET;
			minus = 0;
		}
	}
	else if (rtc_time < sys_time)
	{
		if (0 != minus)
		{
			minus--;
		} else if (RTC_SMOOTHCALIB_PLUSPULSES_RESET == plus)
		{
			plus = RTC_SMOOTHCALIB_PLUSPULSES_SET;
			minus = 511;
		}
	}

	OS_SYS_GETSEMAPHORE(RtcLock, OS_SYS_TIMEOUT_FOREVER);
		HAL_PWR_EnableBkUpAccess();
		status = HAL_RTCEx_SetSmoothCalib(&hrtc, RTC_SMOOTHCALIB_PERIOD_32SEC, plus, minus);
		HAL_PWR_DisableBkUpAccess();
	OS_SYS_POSTSEMAPHORE(RtcLock);

	if (HAL_OK != status)
	{
		PRINTF("Failed to write RTC_CALR. status = %d\r\n", status);
	}

	calr = hrtc.Instance->CALR;
	PRINTF("<%s: diff = %d calr = 0x%08x plus = %u minus = %u pulses = %d\r\n", __FUNCTION__, (uint32_t)(rtc_time - sys_time), calr, plus, minus, (512 * ((0 == plus) ? 0 : 1)) - minus);

}

// Just initialize the RTC code (HW shoudl already be set up at this point).
//
int rtc_init(void)
{
	OS_SYS_CREATESEMAPHORE(RtcLock, 1);
	return 0;
}
#endif // INCLUDE_RTC

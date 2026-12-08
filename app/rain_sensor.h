#ifndef __RAIN_SENSOR_H
#define __RAIN_SENSOR_H

#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_adc.h"

#define RAIN_ADC_CH         ADC_CHANNEL_1   /* PA1 */

/* 低于阈值 = 有雨。实测 dry=3150, wet=1510 */
#define RAIN_THRESHOLD_ADC  2300

int rain_sensor_init(void);
int rain_sensor_read_raw(void);   /* 原始 ADC，失败 -1 */
int rain_is_detected(void);       /* 1=有雨 0=无雨 */

#endif /* __RAIN_SENSOR_H */

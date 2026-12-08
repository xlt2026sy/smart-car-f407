#ifndef __ADC_H
#define __ADC_H

#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_adc.h"
#include <stdint.h>

int      adc_init(void);
uint32_t adc_read(uint32_t channel);   /* 读 ADC1 单通道，失败返回 0xFFFFFFFF */

#endif /* __ADC_H */

#ifndef __ADC_H
#define __ADC_H

#include "stm32f4xx_hal.h"   /* uint32_t / ADC 类型 */
#include <stdint.h>

/* 注意: 本头文件不 include board.h —— 否则会把 DBG_TAG 的默认定义
 * 提前拉进来, 导致 .c 里 #define DBG_TAG "adc" 变成重复定义 */

int      adc_init(void);
uint32_t adc_read(uint32_t channel);   /* 读 ADC1 单通道, 失败返回 0xFFFFFFFF */

#endif /* __ADC_H */

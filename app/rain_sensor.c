#include "rain_sensor.h"
#define DBG_TAG "rain"
#include "board.h"
#include "adc.h"

int rain_sensor_init(void)
{
    /* PA1 已在 adc_init() 里配为模拟输入 */
    return adc_init();
}

int rain_sensor_read_raw(void)
{
    uint32_t value = adc_read(RAIN_ADC_CH);
    if (value == 0xFFFFFFFF) return -1;
    return (int)value;
}

/* 有雨 = 传感器表面有水导电 → 电压下降 → ADC 值低 */
int rain_is_detected(void)
{
    int adc = rain_sensor_read_raw();
    if (adc < 0) return 0;   /* 读失败不阻止灌溉 */

    int raining = (adc < RAIN_THRESHOLD_ADC);
    LOG_D("Rain ADC=%d threshold=%d raining=%d", adc, RAIN_THRESHOLD_ADC, raining);
    return raining;
}

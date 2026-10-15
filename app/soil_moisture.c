#include "soil_moisture.h"
#define DBG_TAG "soil"
#include "board.h"
#include "adc.h"

#define SOIL_ADC_CH    ADC_CHANNEL_0   /* PA0 */

/* 实测校准: 空气 1038, 水中 607 */
#define DRY_AIR_ADC    1038
#define WATER_ADC      607

int soil_moisture_init(void)
{
    return adc_init();
}

int soil_moisture_read(void)
{
    uint32_t value = adc_read(SOIL_ADC_CH);
    if (value == 0xFFFFFFFF) return -1;

    int moisture;
    if (value >= DRY_AIR_ADC) {
        moisture = 0;
    } else if (value <= WATER_ADC) {
        moisture = 100;
    } else {
        moisture = 100 - (int)((value - WATER_ADC) * 100 /
                               (DRY_AIR_ADC - WATER_ADC));
    }

    LOG_D("ADC=%lu, moisture=%d%%", value, moisture);
    return moisture;
}

#include "adc.h"
#define DBG_TAG "adc"
#include "board.h"

static ADC_HandleTypeDef hadc1;
static int adc_inited = 0;

/* ==================== 底层配置 (已写好) ==================== */
int adc_init(void)
{
    if (adc_inited) return OK;

    __HAL_RCC_ADC1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    /* PA0(土壤) PA1(雨滴) PA6(电池) 配成模拟输入
     * ANALOG 模式会关掉数字输入缓冲, 所以不需要上下拉 */
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;
    gpio.Pin  = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_6;
    HAL_GPIO_Init(GPIOA, &gpio);

    hadc1.Instance = ADC1;
    hadc1.Init.ClockPrescaler        = ADC_CLOCK_SYNC_PCLK_DIV4;        /* APB2 84MHz /4 = 21MHz (<36MHz 上限) */
    hadc1.Init.Resolution            = ADC_RESOLUTION_12B;              /* 0~4095 */
    hadc1.Init.ScanConvMode          = DISABLE;                         /* 单通道 */
    hadc1.Init.ContinuousConvMode    = DISABLE;                         /* 单次转换 */
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.ExternalTrigConvEdge  = ADC_EXTERNALTRIGCONVEDGE_NONE;   /* 软件触发 */
    hadc1.Init.DataAlign             = ADC_DATAALIGN_RIGHT;
    hadc1.Init.NbrOfConversion       = 1;
    hadc1.Init.DMAContinuousRequests = DISABLE;
    hadc1.Init.EOCSelection          = ADC_EOC_SINGLE_CONV;
    HAL_ADC_Init(&hadc1);

    adc_inited = 1;
    LOG_I("ADC1 init: PA0/PA1/PA6 (12bit)");
    return OK;
}

/* ==================== 下面这段你自己写 ==================== */
uint32_t adc_read(uint32_t channel)
{
    /* TODO 1: 配通道:
     *           ADC_ChannelConfTypeDef cfg = {0};
     *           cfg.Channel      = channel;
     *           cfg.Rank         = 1;
     *           cfg.SamplingTime = ADC_SAMPLETIME_3CYCLES;
     *           HAL_ADC_ConfigChannel(&hadc1, &cfg);
     */

    /* TODO 2: 启动转换: HAL_ADC_Start(&hadc1); */
    if (!adc_inited) return 0xFFFFFFFF;
    HAL_ADC_Start(&hadc1);
      if (HAL_ADC_PollForConversion(&hadc1, 10) != HAL_OK) {
          HAL_ADC_Stop(&hadc1);
          return 0xFFFFFFFF;
      }
     uint32_t val= HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);
    return val;


    /* TODO 3: 等转换完成, 带超时:
     *           HAL_ADC_PollForConversion(&hadc1, 10)
     *           返回值 != HAL_OK -> 先 HAL_ADC_Stop(&hadc1); 再 return 0xFFFFFFFF;
     */

    /* TODO 4: 取值 + 收尾:
     *           uint32_t val = HAL_ADC_GetValue(&hadc1);
     *           HAL_ADC_Stop(&hadc1);
     *           return val;
     */
}

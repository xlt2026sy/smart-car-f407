#include "led_indicator.h"
#define DBG_TAG "led"
#include "board.h"

int led_init(void)
{
    __HAL_RCC_GPIOD_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Pin   = LED_LEFT_PIN | LED_RIGHT_PIN;
    HAL_GPIO_Init(LED_LEFT_PORT, &gpio);

    led_all_off();
    LOG_I("LED indicator init: left=PD8, right=PD9");
    return OK;
}

void led_left_on(void)  { HAL_GPIO_WritePin(LED_LEFT_PORT,  LED_LEFT_PIN,  GPIO_PIN_SET); }
void led_left_off(void) { HAL_GPIO_WritePin(LED_LEFT_PORT,  LED_LEFT_PIN,  GPIO_PIN_RESET); }
void led_right_on(void) { HAL_GPIO_WritePin(LED_RIGHT_PORT, LED_RIGHT_PIN, GPIO_PIN_SET); }
void led_right_off(void){ HAL_GPIO_WritePin(LED_RIGHT_PORT, LED_RIGHT_PIN, GPIO_PIN_RESET); }

void led_all_off(void)
{
    led_left_off();
    led_right_off();
}

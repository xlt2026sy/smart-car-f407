#include "buzzer.h"
#define DBG_TAG "buzzer"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"

static int buzzer_inited = 0;

int buzzer_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin   = BUZZER_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(BUZZER_PORT, &gpio);

    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_SET);  /* PNP: HIGH=关 */
    buzzer_inited = 1;
    LOG_I("Buzzer init success on PA5");
    return OK;
}

void buzzer_on(void)
{
    if (!buzzer_inited) return;
    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_RESET);  /* PNP: LOW=开 */
}

void buzzer_off(void)
{
    if (!buzzer_inited) return;
    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_SET);    /* PNP: HIGH=关 */
}

void buzzer_beep(int times, int on_ms, int off_ms)
{
    for (int i = 0; i < times; i++) {
        buzzer_on();
        vTaskDelay(pdMS_TO_TICKS(on_ms));
        buzzer_off();
        if (i < times - 1)
            vTaskDelay(pdMS_TO_TICKS(off_ms));
    }
}

void buzzer_warning(void)
{
    buzzer_on();
    vTaskDelay(pdMS_TO_TICKS(100));
    buzzer_off();
}

void buzzer_alarm_start(void)
{
    buzzer_on();
}

void buzzer_alarm_stop(void)
{
    buzzer_off();
}

#include "tracking.h"
#define DBG_TAG "tracking"
#include "board.h"

static int track_inited = 0;

int tracking_init(void)
{
    __HAL_RCC_GPIOC_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    gpio.Pin  = TRACK_LEFT_PIN | TRACK_MIDDLE_PIN | TRACK_RIGHT_PIN;  /* 都在 GPIOC */
    HAL_GPIO_Init(GPIOC, &gpio);

    track_inited = 1;
    LOG_I("Tracking init: L=PC0, M=PC5, R=PC4 (white=0 black=1)");
    return OK;
}

uint8_t tracking_read(void)
{
    uint8_t state = 0;
    if (!track_inited) return 0;

    if (HAL_GPIO_ReadPin(TRACK_LEFT_PORT,   TRACK_LEFT_PIN)   == GPIO_PIN_SET) state |= TRACK_LEFT;
    if (HAL_GPIO_ReadPin(TRACK_MIDDLE_PORT, TRACK_MIDDLE_PIN) == GPIO_PIN_SET) state |= TRACK_MIDDLE;
    if (HAL_GPIO_ReadPin(TRACK_RIGHT_PORT,  TRACK_RIGHT_PIN)  == GPIO_PIN_SET) state |= TRACK_RIGHT;
    return state;
}

int tracking_line_detected(void)
{
    return tracking_read() != 0;
}

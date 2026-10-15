#include "servo.h"

/* 舵机：TIM3 CH4 (PC9)，50Hz。APB1=42MHz，TIM3 时钟=84MHz */
TIM_HandleTypeDef htim3_servo;

void servo_init(void)
{
    __HAL_RCC_TIM3_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pin = GPIO_PIN_9;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF2_TIM3;
    HAL_GPIO_Init(GPIOC, &gpio);

    htim3_servo.Instance = TIM3;
    htim3_servo.Init.Prescaler = 84 - 1;      /* 84MHz → 1MHz */
    htim3_servo.Init.Period = 20000 - 1;      /* 20ms = 50Hz */
    htim3_servo.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim3_servo.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim3_servo.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    HAL_TIM_PWM_Init(&htim3_servo);

    TIM_OC_InitTypeDef oc = {0};
    oc.OCMode = TIM_OCMODE_PWM1;
    oc.Pulse = 1500;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    HAL_TIM_PWM_ConfigChannel(&htim3_servo, &oc, TIM_CHANNEL_4);

    HAL_TIM_PWM_Start(&htim3_servo, TIM_CHANNEL_4);
}

void servo_down(void) { __HAL_TIM_SetCompare(&htim3_servo, TIM_CHANNEL_4, 1500); }
void servo_up(void)   { __HAL_TIM_SetCompare(&htim3_servo, TIM_CHANNEL_4, 500);  }

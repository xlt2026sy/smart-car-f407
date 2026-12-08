#include "servo.h"
#define DBG_TAG "servo"
#include "board.h"

/* TIM3 时钟 84MHz (APB1=42MHz, 定时器×2)
 * PSC = 84-1  -> 84MHz / 84 = 1MHz  -> 1 tick = 1us
 * ARR = 20000-1 -> 20ms 一个周期 = 50Hz
 * 结果: CCR 里填的数字 == 脉宽微秒数 (500 -> 0.5ms) */
#define SERVO_PERIOD  20000
#define SERVO_MIN_US  500
#define SERVO_MAX_US  2500

static TIM_HandleTypeDef htim3;

/* ==================== 引脚/定时器配置 (底层, 已写好) ==================== */
void servo_init(void)
{
    __HAL_RCC_TIM3_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    /* PC9 = TIM3_CH4 (AF2), 舵机 50Hz 信号用低速即可 */
    GPIO_InitTypeDef af = {0};
    af.Mode      = GPIO_MODE_AF_PP;
    af.Pull      = GPIO_NOPULL;
    af.Speed     = GPIO_SPEED_FREQ_LOW;
    af.Alternate = GPIO_AF2_TIM3;
    af.Pin       = GPIO_PIN_9;
    HAL_GPIO_Init(GPIOC, &af);

    /* PSC=83 -> 1us/tick, ARR=20000-1 -> 20ms (50Hz) */
    htim3.Instance               = TIM3;
    htim3.Init.Prescaler         = 84 - 1;
    htim3.Init.Period            = SERVO_PERIOD - 1;
    htim3.Init.CounterMode       = TIM_COUNTERMODE_UP;
    htim3.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    HAL_TIM_PWM_Init(&htim3);

    /* CH4 配成 PWM1, 初始 1500us (中位) */
    TIM_OC_InitTypeDef oc = {0};
    oc.OCMode     = TIM_OCMODE_PWM1;
    oc.Pulse      = 1500;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    HAL_TIM_PWM_ConfigChannel(&htim3, &oc, TIM_CHANNEL_4);

    /* 舵机要持续收到脉冲: 只在这里 Start 一次, 之后只改 CCR */
    HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4);

    LOG_I("Servo init: TIM3 CH4 50Hz (1us/tick) on PC9");
}

/* ==================== 下面这段你自己写 ==================== */
void servo_set_angle(int angle)
{
    /* TODO 1: 限幅 angle 到 0..180 */
    /* TODO 2: pulse = SERVO_MIN_US + angle * (SERVO_MAX_US - SERVO_MIN_US) / 180
     *         自检: angle=0   -> ?us
     *               angle=180 -> ?us
     *               angle=90  -> ?us */
    /* TODO 3: __HAL_TIM_SetCompare(&htim3, TIM_CHANNEL_4, pulse);
     *         注意: 这里不要再 HAL_TIM_PWM_Start —— 舵机要常开 */
    if (angle > 180) {
        angle =180;
    }
    if (angle < 0) {
        angle = 0;
    }
    uint32_t pulse = SERVO_MIN_US + angle * (SERVO_MAX_US - SERVO_MIN_US) / 180;
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, pulse);
}


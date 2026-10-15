#include "motor.h"
#define DBG_TAG "motor"
#include "board.h"
#include <stdlib.h>

/* 左右轮速度校准 (%) */
#define MOTOR_LEFT_TRIM   100
#define MOTOR_RIGHT_TRIM  92

/* TIM4 时钟 84MHz，20kHz → ARR = 84000000 / 20000 = 4200 */
#define PWM_PERIOD  4200

typedef struct {
    GPIO_TypeDef *dir1_port;
    uint16_t      dir1_pin;
    GPIO_TypeDef *dir2_port;
    uint16_t      dir2_pin;
    uint32_t      channel;      /* TIM_CHANNEL_3 / TIM_CHANNEL_4 */
} motor_hw_t;

static TIM_HandleTypeDef htim4_motor;

static const motor_hw_t motors[MOTOR_ID_NUM] = {
    { MOTOR_L_DIR1_PORT, MOTOR_L_DIR1_PIN, MOTOR_L_DIR2_PORT, MOTOR_L_DIR2_PIN, TIM_CHANNEL_3 },
    { MOTOR_R_DIR1_PORT, MOTOR_R_DIR1_PIN, MOTOR_R_DIR2_PORT, MOTOR_R_DIR2_PIN, TIM_CHANNEL_4 },
};

static void motor_pin_init(void)
{
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* PD14/PD15 = TIM4 CH3/CH4 (AF2) */
    GPIO_InitTypeDef af = {0};
    af.Mode = GPIO_MODE_AF_PP;
    af.Pull = GPIO_NOPULL;
    af.Speed = GPIO_SPEED_FREQ_HIGH;
    af.Alternate = GPIO_AF2_TIM4;
    af.Pin = GPIO_PIN_14 | GPIO_PIN_15;
    HAL_GPIO_Init(GPIOD, &af);

    /* 方向引脚 PB12-PB15 推挽输出 */
    GPIO_InitTypeDef dir = {0};
    dir.Mode = GPIO_MODE_OUTPUT_PP;
    dir.Pull = GPIO_NOPULL;
    dir.Speed = GPIO_SPEED_FREQ_LOW;
    dir.Pin = GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15;
    HAL_GPIO_Init(GPIOB, &dir);
}

int motor_init(void)
{
    __HAL_RCC_TIM4_CLK_ENABLE();
    motor_pin_init();

    htim4_motor.Instance = TIM4;
    htim4_motor.Init.Prescaler = 0;
    htim4_motor.Init.Period = PWM_PERIOD - 1;
    htim4_motor.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim4_motor.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim4_motor.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    HAL_TIM_PWM_Init(&htim4_motor);

    TIM_OC_InitTypeDef oc = {0};
    oc.OCMode = TIM_OCMODE_PWM1;
    oc.Pulse = 0;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    HAL_TIM_PWM_ConfigChannel(&htim4_motor, &oc, TIM_CHANNEL_3);
    HAL_TIM_PWM_ConfigChannel(&htim4_motor, &oc, TIM_CHANNEL_4);

    motor_brake_all();
    LOG_I("Motor init: TIM4 CH3/CH4 20kHz, dir PB12-15");
    return OK;
}

static void motor_set_dir(const motor_hw_t *m, int forward)
{
    if (forward) {
        HAL_GPIO_WritePin(m->dir1_port, m->dir1_pin, GPIO_PIN_SET);
        HAL_GPIO_WritePin(m->dir2_port, m->dir2_pin, GPIO_PIN_RESET);
    } else {
        HAL_GPIO_WritePin(m->dir1_port, m->dir1_pin, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(m->dir2_port, m->dir2_pin, GPIO_PIN_SET);
    }
}

static void motor_brake_pin(const motor_hw_t *m)
{
    HAL_GPIO_WritePin(m->dir1_port, m->dir1_pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(m->dir2_port, m->dir2_pin, GPIO_PIN_RESET);
}

int motor_speed(enum motor_id id, int speed)
{
    if (id >= MOTOR_ID_NUM) return ERROR;
    const motor_hw_t *m = &motors[id];

    if (speed == 0) {
        motor_brake_pin(m);
        HAL_TIM_PWM_Stop(&htim4_motor, m->channel);
        return OK;
    }

    if (speed > 100)  speed = 100;
    if (speed < -100) speed = -100;

    motor_set_dir(m, speed > 0);

    uint32_t pulse = (PWM_PERIOD * abs(speed)) / 100;
    __HAL_TIM_SET_COMPARE(&htim4_motor, m->channel, pulse);
    HAL_TIM_PWM_Start(&htim4_motor, m->channel);
    return OK;
}

void motor_set_speed(int left_speed, int right_speed)
{
    left_speed  = (left_speed  * MOTOR_LEFT_TRIM)  / 100;
    right_speed = (right_speed * MOTOR_RIGHT_TRIM) / 100;
    motor_speed(MOTOR_ID_LEFT, left_speed);
    motor_speed(MOTOR_ID_RIGHT, right_speed);
}

void motor_brake(enum motor_id id) { motor_speed(id, 0); }

void motor_brake_all(void)
{
    motor_speed(MOTOR_ID_LEFT, 0);
    motor_speed(MOTOR_ID_RIGHT, 0);
}

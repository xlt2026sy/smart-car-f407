#include "motor.h"
#define DBG_TAG "motor"
#include "board.h"
#include <stdlib.h>   /* abs() */

/* TIM4 时钟 84MHz, 目标 20kHz: ARR = 84_000_000 / 20_000 = 4200 */
#define PWM_PERIOD  4200

static TIM_HandleTypeDef htim4;

/* ==================== 引脚配置 (底层, 已写好) ==================== */
static void motor_pin_init(void)
{
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* PD14 = TIM4_CH3 (AF2), 复用推挽 */
    GPIO_InitTypeDef af = {0};
    af.Mode      = GPIO_MODE_AF_PP;
    af.Pull      = GPIO_NOPULL;
    af.Speed     = GPIO_SPEED_FREQ_HIGH;
    af.Alternate = GPIO_AF2_TIM4;
    af.Pin       = GPIO_PIN_14;
    HAL_GPIO_Init(GPIOD, &af);

    /* 方向脚 PB13(DIR1) / PB12(DIR2), 推挽输出 */
    GPIO_InitTypeDef dir = {0};
    dir.Mode  = GPIO_MODE_OUTPUT_PP;
    dir.Pull  = GPIO_NOPULL;
    dir.Speed = GPIO_SPEED_FREQ_LOW;
    dir.Pin   = MOTOR_L_DIR1_PIN | MOTOR_L_DIR2_PIN;   /* PB13 | PB12 */
    HAL_GPIO_Init(MOTOR_L_DIR1_PORT, &dir);
}

int motor_init(void)
{
    __HAL_RCC_TIM4_CLK_ENABLE();   /* 定时器时钟 */
    motor_pin_init();              /* 引脚配置 */

    /* 定时器基础: 84MHz, PSC=0, ARR=4200-1 -> 20kHz */
    htim4.Instance               = TIM4;
    htim4.Init.Prescaler         = 0;
    htim4.Init.Period            = PWM_PERIOD - 1;
    htim4.Init.CounterMode       = TIM_COUNTERMODE_UP;
    htim4.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim4.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    HAL_TIM_PWM_Init(&htim4);

    /* CH3 配成 PWM1 模式, 初始占空比 0 */
    TIM_OC_InitTypeDef oc = {0};
    oc.OCMode     = TIM_OCMODE_PWM1;
    oc.Pulse      = 0;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    HAL_TIM_PWM_ConfigChannel(&htim4, &oc, TIM_CHANNEL_3);

    /* 上电先刹车: 方向脚拉低 */
    HAL_GPIO_WritePin(MOTOR_L_DIR1_PORT, MOTOR_L_DIR1_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(MOTOR_L_DIR2_PORT, MOTOR_L_DIR2_PIN, GPIO_PIN_RESET);

    LOG_I("Motor init: TIM4 CH3 20kHz, dir PB13/PB12");
    return OK;
}

/* ==================== 下面这段你自己写 ==================== */
void motor_set_speed(int speed)
{
    /* TODO 1: 限幅 speed 到 -100..100 */
    /* TODO 2: 方向: speed>0 → PB13=1, PB12=0
     *               speed<0 → PB13=0, PB12=1
     *               speed=0 → 两脚都 0 (刹车) */
    /* TODO 3: pulse = PWM_PERIOD * abs(speed) / 100 (注意 speed=0 时别 start) */
    /* TODO 4: __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_3, pulse);
     *         HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_3); */
    if (speed < -100){
        speed = -100;
    }else if (speed > 100){
        speed = 100;
    }
    if (speed > 0){
        HAL_GPIO_WritePin(MOTOR_L_DIR1_PORT,MOTOR_L_DIR1_PIN,GPIO_PIN_SET);
        HAL_GPIO_WritePin(MOTOR_L_DIR2_PORT, MOTOR_L_DIR2_PIN, GPIO_PIN_RESET);
    }
    if (speed < 0){
        HAL_GPIO_WritePin(MOTOR_L_DIR1_PORT,MOTOR_L_DIR1_PIN,GPIO_PIN_RESET);
        HAL_GPIO_WritePin(MOTOR_L_DIR2_PORT, MOTOR_L_DIR2_PIN, GPIO_PIN_SET);
    }
    if (speed == 0){
        HAL_GPIO_WritePin(MOTOR_L_DIR1_PORT,MOTOR_L_DIR1_PIN,GPIO_PIN_RESET);
        HAL_GPIO_WritePin(MOTOR_L_DIR2_PORT, MOTOR_L_DIR2_PIN, GPIO_PIN_RESET);
    }
    uint16_t pulse = PWM_PERIOD * abs(speed) / 100;
    if (speed!= 0){
        __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_3, pulse);
        HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_3);
    }else{HAL_TIM_PWM_Stop(&htim4, TIM_CHANNEL_3);}



}

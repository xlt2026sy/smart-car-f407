/*
 * 练习 3 / 阶段③：接口收窄 —— 这一题主要是「删」
 * ============================================================
 * 下面是阶段②的通用接口。但业务只需要两个位置：
 *      压下去 = 1500 µs
 *      抬起来 = 500 µs
 *
 * 要求：把它改成两个无参函数 servo_down() / servo_up()。
 *
 * 注意：这一阶段不是"加代码"，是"减代码"。删完之后
 *       SERVO_MIN_US / SERVO_MAX_US / SERVO_ANGLE_MAX 这三个宏
 *       也应该一起消失 —— 常量跟着接口一起死。
 *
 * 【参考答案】app/servo.c 第 37-38 行（就两行）
 * ============================================================
 */
#include "stm32f4xx_hal.h"

extern TIM_HandleTypeDef htim3_servo;

/* 改造前（阶段②的形态）： */
void servo_set_angle(int angle)
{
    if (angle > 180) angle = 180;
    if (angle < 0)   angle = 0;
    uint32_t pulse = 500 + angle * (2500 - 500) / 180;
    __HAL_TIM_SetCompare(&htim3_servo, TIM_CHANNEL_4, pulse);
}

/* TODO: 把上面这个函数删掉，换成下面两个无参函数
 *
 * void servo_down(void)
 * {
 *
 * }
 *
 * void servo_up(void)
 * {
 *
 * }
 */
void servo_down(void){__HAL_TIM_SetCompare(&htim3_servo, TIM_CHANNEL_4, 1500);}
void servo_up(void){__HAL_TIM_SetCompare(&htim3_servo, TIM_CHANNEL_4, 500);}
/* ==================== 三问（比代码更重要）====================
 * 1. 为什么要删掉 set_angle？
 *    （提示：机械只有两个位置，留接口 = 误导调用者）
 *
 * 2. 为什么不是 servo_move(1) / servo_move(0)？
 *    （提示：传参就丢掉了"这个函数只有一个意思"的表达力）
 *
 * 3. 删了 set_angle 之后，那几个 _US 宏为什么也要删？
 *    （提示：留着就是死代码，下一个人会以为还能用）
 */

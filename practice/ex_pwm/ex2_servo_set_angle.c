/*
 * 练习 2 / 阶段②：把计数值翻译成角度
 * ============================================================
 * 目标：servo_set_angle(int angle)
 *       输入 0~180，内部限幅，输出 500~2500 µs 的脉宽。
 *
 * 【先手算三个点，写在纸上】
 *   angle = 0   →  ?  µs
 *   angle = 90  →  ?  µs
 *   angle = 180 →  ?  µs
 * 算不出来就别写代码 —— 这一层存在的意义就是"单位换算只写一次"。
 *
 * 【参考答案】practice/servo.c 第 54-71 行
 * ============================================================
 */
#include "stm32f4xx_hal.h"

#define SERVO_MIN_US     500
#define SERVO_MAX_US     2500
#define SERVO_ANGLE_MAX  180

extern TIM_HandleTypeDef htim3_servo;   /* 由 servo_init 准备好 */

void servo_set_angle(int angle)
{
    /* TODO 1: 限幅到 0..180
     * 提示：两个 if 就够了，不要用 % 取模
     * 坑：不限幅 → 会算出超出机械行程的脉宽，舵机撞限位 */
    if (angle < 0) angle = 0;
    if (angle > 180) angle = 180;

    /* TODO 2: 写出 angle → pulse 的映射
     * 提示：线性映射 = 起点 + 比例 × (终点 - 起点)
     * 坑：漏掉起点偏移，0° 会算成 0 µs（舵机不动） */
     uint32_t pulse = SERVO_MIN_US + (uint32_t)angle * (SERVO_MAX_US - SERVO_MIN_US) / SERVO_ANGLE_MAX;
    /* TODO 3: 写入 CH4 的比较寄存器
     * 提示：__HAL_TIM_SetCompare(&htim3_servo, TIM_CHANNEL_4, pulse)
     * 坑：这里绝对不要再 HAL_TIM_PWM_Start —— 舵机需要持续脉冲 */
     __HAL_TIM_SetCompare(&htim3_servo, TIM_CHANNEL_4, pulse);
}

/* ==================== 改错题 ====================
 * 下面这行错在哪？在什么输入下会暴露？
 *
 *     uint32_t pulse = angle * SERVO_MAX_US / 180;
 *
 * 提示：分别代 angle = 0 / 90 / 180 算一下，看看哪个对。
 */

/* ==================== 自检 ====================
 * 1. 为什么换算必须放在驱动层，而不是让业务层自己算？
 * 2. 如果舵机换成 400~2600 µs 的型号，要改哪几行？
 * 3. 为什么 set_angle 里不启动 PWM 也不会出错？
 */

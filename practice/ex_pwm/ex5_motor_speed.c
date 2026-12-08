/*
 * 练习 5：电机侧的双向量
 * ============================================================
 * 舵机只有"角度"一个量，电机有"方向 + 力度"两个量，
 * 所以接口要能接受负数：speed 取 -100 ~ +100。
 *
 * 三个分支必须分开想清楚：
 *   speed > 0  正转
 *   speed == 0 刹车（不是 0% 占空比！）
 *   speed < 0  反转
 *
 * 【参考答案】app/motor.c 第 94-114 行
 * ============================================================
 */
#include "stm32f4xx_hal.h"
#include <stdlib.h>          /* abs() */

#define PWM_PERIOD  4200     /* 84 MHz / 4200 = 20 kHz */

extern TIM_HandleTypeDef htim4_motor;

enum motor_id { MOTOR_ID_LEFT = 0, MOTOR_ID_RIGHT, MOTOR_ID_NUM };

/* 由你实现的两个辅助函数（可以先用空壳） */
static void motor_set_dir(enum motor_id id, int forward);
static void motor_brake_pin(enum motor_id id);

int motor_speed(enum motor_id id, int speed)
{
    /* TODO 0: 限幅到 -100 .. +100
     * 提示：上层 P 控制算出来的值一定会超界 */

    /* TODO 1: speed == 0 单独处理
     * 提示：方向脚拉低 + 停 PWM
     * 坑：如果让它走"0% 占空比"分支，电机会滑行而不是刹车 */

    /* TODO 2: 按符号设方向 */

    /* TODO 3: 算占空比并写入 CCR
     * 提示：|speed| × ARR / 100
     * 坑：漏掉 abs()，负数会变成巨大的无符号数 */

    return 0;
}

/* ==================== 改错题 ====================
 * 下面这行在 speed = -25 时会发生什么？
 *
 *     uint32_t pulse = (PWM_PERIOD * speed) / 100;
 *
 * 提示：想一下 -1050 赋给 uint32_t 是多少，再想它和 ARR(4199) 的大小关系。
 * 现象：倒车时电机全速。
 */

/* ==================== 自检 ====================
 * 1. 为什么"零速"不能走正负分支的自然结果？
 * 2. 刹车和滑行在 H 桥上是哪两种引脚状态？
 * 3. 为什么限幅放在驱动层，而不是让业务层保证不超界？
 */

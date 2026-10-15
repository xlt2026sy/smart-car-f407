/*
 * board.h — 板级引脚定义 + 公共工具（FreeRTOS 版）
 *
 * 原 RT-Thread 项目用 GET_PIN(port, pin) 和 rt_pin_* 操作 GPIO，
 * 这里统一改成 HAL 的 GPIO_TypeDef* + GPIO_PIN_x 组合，集中在本文档维护。
 */
#ifndef __BOARD_H
#define __BOARD_H

#include "stm32f4xx_hal.h"
#include <stdio.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== 日志（替代 RT-Thread rtdbg） ==================== */
/* 每个 .c 文件在 include board.h 前可先 #define DBG_TAG "模块名" */
#ifndef DBG_TAG
#define DBG_TAG "app"
#endif

#define LOG_E(fmt, ...)  printf("[E][%s] " fmt "\r\n", DBG_TAG, ##__VA_ARGS__)
#define LOG_W(fmt, ...)  printf("[W][%s] " fmt "\r\n", DBG_TAG, ##__VA_ARGS__)
#define LOG_I(fmt, ...)  printf("[I][%s] " fmt "\r\n", DBG_TAG, ##__VA_ARGS__)
#define LOG_D(fmt, ...)  printf("[D][%s] " fmt "\r\n", DBG_TAG, ##__VA_ARGS__)

/* ==================== 返回码 ==================== */
#define OK      0
#define ERROR   (-1)

/* ==================== DWT 微秒级精确延时 ==================== */
/* 基于 Cortex-M4 周期计数器，168MHz 下 1 微秒 = 168 个周期 */
static inline void dwt_init(void)
{
    if (!(CoreDebug->DEMCR & CoreDebug_DEMCR_TRCENA_Msk)) {
        CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    }
    if (!(DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk)) {
        DWT->CYCCNT = 0;
        DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    }
}

static inline void delay_us(uint32_t us)
{
    dwt_init();
    uint32_t start = DWT->CYCCNT;
    uint32_t ticks = us * (SystemCoreClock / 1000000);
    while ((DWT->CYCCNT - start) < ticks);
}

/* ==================== 引脚定义 ==================== */

/* --- 电机方向（左/右，各 2 脚） --- */
#define MOTOR_L_DIR1_PORT   GPIOB
#define MOTOR_L_DIR1_PIN    GPIO_PIN_13
#define MOTOR_L_DIR2_PORT   GPIOB
#define MOTOR_L_DIR2_PIN    GPIO_PIN_12
#define MOTOR_R_DIR1_PORT   GPIOB
#define MOTOR_R_DIR1_PIN    GPIO_PIN_14
#define MOTOR_R_DIR2_PORT   GPIOB
#define MOTOR_R_DIR2_PIN    GPIO_PIN_15

/* --- 循迹（LM393，上拉输入，白=0 黑=1） --- */
#define TRACK_LEFT_PORT     GPIOC
#define TRACK_LEFT_PIN      GPIO_PIN_0
#define TRACK_MIDDLE_PORT   GPIOC
#define TRACK_MIDDLE_PIN    GPIO_PIN_5
#define TRACK_RIGHT_PORT    GPIOC
#define TRACK_RIGHT_PIN     GPIO_PIN_4

/* --- 超声波 HC-SR04 --- */
#define ULTRA_TRIG_PORT     GPIOB
#define ULTRA_TRIG_PIN      GPIO_PIN_0
#define ULTRA_ECHO_PORT     GPIOB
#define ULTRA_ECHO_PIN      GPIO_PIN_1

/* --- 蜂鸣器（PA5，PNP 三极管，低电平有效） --- */
#define BUZZER_PORT         GPIOA
#define BUZZER_PIN          GPIO_PIN_5

/* --- 转向灯 LED（PD8/PD9） --- */
#define LED_LEFT_PORT       GPIOD
#define LED_LEFT_PIN        GPIO_PIN_8
#define LED_RIGHT_PORT      GPIOD
#define LED_RIGHT_PIN       GPIO_PIN_9

/* --- 水泵继电器（PE2，高电平触发） --- */
#define PUMP_PORT           GPIOE
#define PUMP_PIN            GPIO_PIN_2

/* --- DS18B20（PB9，单总线） --- */
#define DS18B20_PORT        GPIOB
#define DS18B20_PIN         GPIO_PIN_9

#ifdef __cplusplus
}
#endif

#endif /* __BOARD_H */

#ifndef __UART_H
#define __UART_H

#include "stm32f4xx_hal.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include <stdint.h>

/* 注意: 本头文件不 include board.h —— 避免 DBG_TAG 重复定义 */

/* CubeMX 生成的全局串口句柄 (真实工程定义在 Core/Src/usart.c) */
extern UART_HandleTypeDef huart2;   /* USART2: ESP32-CAM, PD5/PD6, 115200 */
extern UART_HandleTypeDef huart3;   /* USART3: Bluetooth, PB10/PB11, 9600  */

#define UART_LINE_BUF_SIZE  256

/*
 * 行接收器:
 *   HAL_UART_Receive_IT 每次收 1 字节 -> ISR 往 line[w] 里攒
 *   攒到 '\r' 或 '\n' -> 换片 + 给信号量 -> 任务醒来读 line[full]
 *
 * 双缓冲:  ISR 写 w 片, 任务读 full 片, 互不干扰
 * discard: 一行超过 BUF_SIZE-1 还没换行 -> 丢弃后续字节, 直到换行
 */
typedef struct {
    UART_HandleTypeDef *huart;
    uint8_t             rx_byte;        /* 单字节中断接收缓冲 */
    char                line[2][UART_LINE_BUF_SIZE];
    uint16_t            len;            /* 当前片已写长度 */
    volatile uint8_t    w;              /* ISR 正在写的片号 (0/1) */
    volatile uint8_t    full;           /* 最近写完、待任务读取的片号 */
    volatile uint8_t    discard;        /* 溢出丢弃标志 */
    SemaphoreHandle_t   sem;            /* 收到一行 = give */
} uart_line_t;

int  uart_line_init(uart_line_t *l, UART_HandleTypeDef *huart);
int  uart_send(UART_HandleTypeDef *huart, const uint8_t *data, uint16_t len);
int  uart_send_str(UART_HandleTypeDef *huart, const char *str);

/* 阻塞等一行: 0=成功, -1=参数错, -2=超时 */
int  uart_recv_line(uart_line_t *l, char *out, int max, uint32_t timeout_ms);

/* 返回最近收到的那一行 (给"自己 take 信号量"的调用方用) */
const char *uart_line_get(uart_line_t *l);

#endif /* __UART_H */

#ifndef __UART_H
#define __UART_H

#include "stm32f4xx_hal.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include <stdint.h>

/* CubeMX 生成的全局串口句柄 */
extern UART_HandleTypeDef huart2;   /* USART2: ESP32-CAM  (PD5/PD6, 115200) */
extern UART_HandleTypeDef huart3;   /* USART3: Bluetooth  (PB10/PB11, 9600) */

#define UART_LINE_BUF_SIZE  256

/*
 * 行接收器：HAL_UART_Receive_IT 逐字节接收，
 * 收到 '\r' 或 '\n' 时把整行写入 line 并释放二进制信号量。
 * 所有串口共用一个 HAL_UART_RxCpltCallback（定义在 uart.c）。
 */
typedef struct {
    UART_HandleTypeDef *huart;
    uint8_t             rx_byte;    /* 单字节中断接收缓冲 */
    char                line[2][UART_LINE_BUF_SIZE];
    uint16_t            len;
    volatile uint8_t    w; /* ISR 正在写的片号 */
    volatile uint8_t    full;  /* 最近完成、待任务读取的片号 */
    volatile uint8_t    discard; /*是 ISR 写（满了置 1、行尾清 0）*/
    SemaphoreHandle_t   sem;        /* 收到一行 = give */
} uart_line_t;

int  uart_line_init(uart_line_t *l, UART_HandleTypeDef *huart);
int  uart_send(UART_HandleTypeDef *huart, const uint8_t *data, uint16_t len);
int  uart_send_str(UART_HandleTypeDef *huart, const char *str);
/* 阻塞等待一行；超时返回 -2，成功 0 */
int  uart_recv_line(uart_line_t *l, char *out, int max, uint32_t timeout_ms);
/* 返回最近收到的那一行（供自行 take 信号量的调用方使用） */
const char *uart_line_get(uart_line_t *l);

#endif /* __UART_H */

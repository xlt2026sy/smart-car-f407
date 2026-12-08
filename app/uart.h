#ifndef __UART_H
#define __UART_H

#include "stm32f4xx_hal.h"
#include "FreeRTOS.h"
#include "queue.h"
#include <stdint.h>

/* CubeMX 生成的全局串口句柄 */
extern UART_HandleTypeDef huart2;   /* USART2: ESP32-CAM  (PD5/PD6, 115200) */
extern UART_HandleTypeDef huart3;   /* USART3: Bluetooth  (PB10/PB11, 9600) */

#define UART_LINE_BUF_SIZE  256
#define UART_QUEUE_DEPTH    4   /* 每路串口排队的最大行数 */

/*
 * 行接收器：HAL_UART_Receive_IT 逐字节接收，
 * 收到 '\r' 或 '\n' 时把整行作为一条消息放入 FreeRTOS 队列（FIFO）。
 * 队列满时丢弃当前新帧并累加 drop 计数；所有串口共用一个
 * HAL_UART_RxCpltCallback（定义在 uart.c）。
 */
typedef struct {
    UART_HandleTypeDef *huart;
    uint8_t             rx_byte;    /* 单字节中断接收缓冲 */
    char                cur[UART_LINE_BUF_SIZE]; /* 当前正在拼的一帧 */
    uint16_t            len;
    volatile uint8_t    discard;    /* 溢出丢弃标志（ISR 写，行尾清 0） */
    QueueHandle_t       queue;      /* 完成帧 FIFO */
    volatile uint16_t   drop;       /* 队列满丢弃计数（观测用） */
} uart_line_t;

int  uart_line_init(uart_line_t *l, UART_HandleTypeDef *huart);
int  uart_send(UART_HandleTypeDef *huart, const uint8_t *data, uint16_t len);
int  uart_send_str(UART_HandleTypeDef *huart, const char *str);
/* 阻塞等待一行；超时返回 -2，成功 0 */
int  uart_recv_line(uart_line_t *l, char *out, int max, uint32_t timeout_ms);
/* 非阻塞排空队列中残留的行 */
void uart_line_flush(uart_line_t *l);

#endif /* __UART_H */

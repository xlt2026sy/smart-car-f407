#include "uart.h"
#define DBG_TAG "uart"
#include "board.h"
#include <string.h>

#define UART_MAX_LINES  4

static uart_line_t *g_lines[UART_MAX_LINES];

int uart_line_init(uart_line_t *l, UART_HandleTypeDef *huart)
{
    int i;
    if (l == NULL || huart == NULL) return -1;
    if (l->queue != NULL) return 0;   /* 已初始化 */

    l->huart = huart;
    l->len = 0;
    l->discard = 0;
    l->drop = 0;
    l->queue = xQueueCreate(UART_QUEUE_DEPTH, UART_LINE_BUF_SIZE);
    if (l->queue == NULL) return -1;

    for (i = 0; i < UART_MAX_LINES; i++) {
        if (g_lines[i] == NULL) {
            g_lines[i] = l;
            break;
        }
    }
    if (i == UART_MAX_LINES) return -1;

    if (HAL_UART_Receive_IT(huart, &l->rx_byte, 1) != HAL_OK)
        return -1;

    return 0;
}

int uart_send(UART_HandleTypeDef *huart, const uint8_t *data, uint16_t len)
{
    if (huart == NULL || data == NULL) return -1;
    return (HAL_UART_Transmit(huart, (uint8_t *)data, len, 100) == HAL_OK) ? 0 : -1;
}

int uart_send_str(UART_HandleTypeDef *huart, const char *str)
{
    if (str == NULL) return -1;
    return uart_send(huart, (const uint8_t *)str, (uint16_t)strlen(str));
}

int uart_recv_line(uart_line_t *l, char *out, int max, uint32_t timeout_ms)
{
    char slot[UART_LINE_BUF_SIZE];
    TickType_t tmo = (timeout_ms == portMAX_DELAY) ? portMAX_DELAY
                                                   : pdMS_TO_TICKS(timeout_ms);

    if (l == NULL || out == NULL || max <= 0) return -1;
    if (xQueueReceive(l->queue, slot, tmo) != pdTRUE)
        return -2;   /* 超时 */

    strncpy(out, slot, max - 1);
    out[max - 1] = '\0';
    return 0;
}

void uart_line_flush(uart_line_t *l)
{
    char slot[UART_LINE_BUF_SIZE];
    if (l == NULL || l->queue == NULL) return;
    while (xQueueReceive(l->queue, slot, 0) == pdTRUE) {
        /* 丢弃残留行 */
    }
}

/*
 * 所有串口共用的接收完成回调（中断上下文）。
 * 逐个字节积累，遇到 '\r' 或 '\n' 把整行送入对应接收器的队列；
 * 队列满则丢弃当前帧并累加 drop 计数。
 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    int i;
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    for (i = 0; i < UART_MAX_LINES; i++) {
        uart_line_t *l = g_lines[i];
        if (l == NULL || l->huart != huart) continue;

        uint8_t ch = l->rx_byte;
        if (ch == '\r' || ch == '\n') {
            if (l->len > 0 && !l->discard) {
                l->cur[l->len] = '\0';
                if (xQueueSendFromISR(l->queue, l->cur,
                                      &xHigherPriorityTaskWoken) != pdPASS) {
                    l->drop++;   /* 队列满：丢当前新帧 */
                }
            }
            l->discard = 0;
            l->len = 0;
        } else {
            if (l->discard) {
                /* 丢弃模式中，跳过该字节 */
            } else if (l->len < UART_LINE_BUF_SIZE - 1) {
                l->cur[l->len++] = ch;
            } else {
                l->discard = 1;   /* 本行溢出，整帧丢弃 */
            }
        }

        HAL_UART_Receive_IT(huart, &l->rx_byte, 1);   /* 重新武装下一字节 */
        break;
    }

    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

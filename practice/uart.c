#include "uart.h"
#define DBG_TAG "uart"
#include "board.h"
#include <string.h>

#define UART_MAX_LINES  4

static uart_line_t *g_lines[UART_MAX_LINES];

/* ==================== 机械活 (已写好) ==================== */

int uart_line_init(uart_line_t *l, UART_HandleTypeDef *huart)
{
    int i;
    if (l == NULL || huart == NULL) return -1;
    if (l->sem != NULL) return 0;          /* 防呆: 已初始化 */

    l->huart = huart;
    l->len= 0;
    l->w = 0;
    l->full = 0;
    l->discard = 0;
    l->sem = xSemaphoreCreateBinary();
    if (l->sem == NULL) return -1;

    /* 登记到全局表, 回调靠它找到对应接收器 */
    for (i =0;i<UART_MAX_LINES;i++){
        if (g_lines[i] ==NULL){g_lines[i] = l; break;}
    }
    if (i == UART_MAX_LINES) return -1;

    /* 武装第一次中断接收: 只收 1 字节 */
    if (HAL_UART_Receive_IT(huart, &l->rx_byte, 1) != HAL_OK) return -1;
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
    if (l == NULL || out == NULL || max <= 0) return -1;
    if (xSemaphoreTake(l->sem, pdMS_TO_TICKS(timeout_ms)) != pdTRUE)
        return -2;                          /* 超时 */

    strncpy(out, l->line[l->full], max - 1);
    out[max - 1] = '\0';
    return 0;
}

const char *uart_line_get(uart_line_t *l)
{
    if (l == NULL) return NULL;
    return l->line[l->full];
}

/* ==================== 你写这一个 ==================== */
/* 中断上下文! 不能阻塞、不能 vTaskDelay、不能 xSemaphoreGive 普通版 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    /* TODO 0: BaseType_t xHigherPriorityTaskWoken = pdFALSE; */
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    /* TODO 1: 遍历 g_lines[0 .. UART_MAX_LINES), 找到 l->huart == huart 的那个;
     *         找不到就 return;
     *         找到后把 l 取出来, 后面都用它
     */
    uart_line_t *l = NULL;
    for (int i=0;i<UART_MAX_LINES;i++){
        if (g_lines[i]->huart == huart){
            l = g_lines[i]; break;
        }

    }
    if (l == NULL) return;
    uint8_t ch= l->rx_byte;
    if (ch == '\r' || ch == '\n'){
        if (l->len > 0 && !l->discard){
            l->line[l->w][l->len] = '\0';
            l->len = 0;
            l->full = l->w;
            l->w = 1 - l->w;
            xSemaphoreGiveFromISR(l->sem, &xHigherPriorityTaskWoken);
        }
        l->discard = 0;
        l->len = 0;
    }else
    {
        if (l->discard)
        {

        }else if (l->len < UART_LINE_BUF_SIZE - 1)
        {
            l->line[l->w][l->len++] = ch;
        }else
        {
            l->discard = 1;
        }
    }
    HAL_UART_Receive_IT(huart, &l->rx_byte, 1);
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}


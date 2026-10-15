#include "uart_test.h"
#include "uart.h"
#include "usart.h"      /* huart2：板载 CH343 USB 转串口 */
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"

#ifdef UART_TEST_MODE

/* 静态实例：本模块独占，不导出 */
static uart_line_t s_test_line;

static void echo_task(void *parameter)
{
    (void)parameter;

    /* ===== 临时诊断：三路串口同时发心跳，定位板载 CH343 接的是哪一路 =====
     * 哪个 HB_USARTx 出现在 PC 串口助手里，就说明 CH343 接的是那一路。
     * 定位完成后，把这段替换回正常的回显逻辑。
     */
    for (;;) {
        uart_send_str(&huart1, "HB_USART1\r\n");
        uart_send_str(&huart2, "HB_USART2\r\n");
        uart_send_str(&huart3, "HB_USART3\r\n");
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void uart_test_start(void)
{
    /* TODO 4：把 s_test_line 绑定到 huart1
     *   提示：uart_line_init(&s_test_line, &huart1)
     *   想一下：这一步做了什么？（注册 + 挂接收中断）
     */
       uart_line_init(&s_test_line,&huart2);
    /* TODO 5：创建 echo_task
     *   提示：xTaskCreate(echo_task, "echo", 512, NULL, 2, NULL)
     *   栈 512 word；优先级 2（测试版本只有它一个任务，优先级无所谓）
     */
    xTaskCreate(echo_task, "echo" , 512 , NULL , 2 , NULL );
}

#endif /* UART_TEST_MODE */

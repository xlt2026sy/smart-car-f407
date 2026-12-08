#include "esp32_cam.h"
#define DBG_TAG "esp32_cam"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "uart.h"
#include <string.h>
#include <stdio.h>

static uart_line_t   esp_line;
static volatile int  esp_ready = 0;

/* ==================== 解析 (已写好) ==================== */
/* ESP32 回包格式:
 *   "3,92,leaf_spot"   -> class_id=3, confidence=92, label="leaf_spot"
 *   "PONG"             -> 探活应答
 *   "ERR..."           -> 出错
 */
static int parse_response(const char *buf, struct disease_result *result)
{
    int class_id, confidence;
    char label[32];

    if (sscanf(buf, "%d,%d,%31[^\r\n]", &class_id, &confidence, label) == 3)
    {
        result->class_id   = class_id;
        result->confidence = confidence;
        strncpy(result->label, label, sizeof(result->label) - 1);
        result->label[sizeof(result->label) - 1] = '\0';
        printf("[esp32] %d,%d,%s\r\n", class_id, confidence, label);
        return OK;
    }

    if (strncmp(buf, "PONG", 4) == 0)
    {
        printf("[esp32] PONG\r\n");
        return OK;
    }

    if (strncmp(buf, "ERR", 3) == 0)
    {
        LOG_E("ESP32 error: %s", buf);
        return ERROR;
    }

    printf("[esp32 raw] %s\r\n", buf);
    LOG_W("esp32_cam: malformed response: %s", buf);
    return ERROR;
}

/* ==================== 初始化 (已写好) ==================== */
int esp32_cam_init(void)
{
    if (esp_ready) return OK;

    if (uart_line_init(&esp_line, &huart2) != 0)
    {
        LOG_E("esp uart line init failed");
        return ERROR;
    }

    /* 等 ESP32 启动完成 (摄像头初始化约 2s), 期间会吐大量日志 */
    vTaskDelay(pdMS_TO_TICKS(3000));
    esp_line.len = 0;
    memset(esp_line.line, 0, sizeof(esp_line.line));
    while (xSemaphoreTake(esp_line.sem, 0) == pdTRUE);   /* 清脏信号量 */

    /* Ping 探活 */
    uart_send_str(&huart2, "P\n");
    if (xSemaphoreTake(esp_line.sem, pdMS_TO_TICKS(2000)) == pdTRUE)
    {
        printf("[esp32 init] %s\r\n", uart_line_get(&esp_line));
    }
    while (xSemaphoreTake(esp_line.sem, 0) == pdTRUE);   /* 再清一次残留 */

    esp_ready = 1;
    LOG_I("ESP32-CAM init success on uart2");
    return OK;
}

void esp32_cam_deinit(void)
{
    esp_ready = 0;
}

int esp32_cam_is_ready(void)
{
    return esp_ready;
}

/* ==================== 你写这一个 ==================== */
int esp32_cam_capture(struct disease_result *result, int32_t timeout_ms)
{
    /* TODO 1: 防呆: !esp_ready || result == NULL
     *         -> LOG_E("ESP32-CAM not ready"); return ERROR;
     */

    /* TODO 2: 清行缓冲:
     *         esp_line.len = 0;
     *         memset(esp_line.line, 0, sizeof(esp_line.line));
     */

    /* TODO 3: 清脏信号量 (关键!):
     *         while (xSemaphoreTake(esp_line.sem, 0) == pdTRUE);
     *         想一想: 不清会读到什么?
     */

    /* TODO 4: 发命令 + 等回复:
     *         uart_send_str(&huart2, "C\n") != 0  -> LOG_E + return ERROR;
     *         xSemaphoreTake(esp_line.sem, pdMS_TO_TICKS(timeout_ms)) != pdTRUE
     *             -> LOG_E("timeout") + return ESP_TIMEOUT;
     */

    /* TODO 5: 解析并返回:
     *         printf("[esp32 raw] %s\r\n", uart_line_get(&esp_line));
     *         return parse_response(uart_line_get(&esp_line), result);
     */
}

/* ============================================================================
 * 调用链详解 —— 一次"拍照识别"从上层到底层再回来
 * ============================================================================
 *
 * 入口有两个:
 *   (a) auto_nav 任务(优先级5) 巡检到十字路口 -> do_inspection()
 *   (b) 蓝牙命令 bt_cmd          -> bluetooth.c:103
 *
 * ---- 第 1 层: 业务层 auto_nav.c  do_inspection() -------------------------
 *   auto_nav.c:249
 *     int cls = -1, cnf = 0;
 *     if (esp32_cam_is_ready()) {          // 没就绪直接跳过, 避免 10s 超时卡住巡检
 *         disease_inspect_scan();          // -> 下一层
 *         cls = disease_get_class();       // 读回模块静态变量 g_class
 *         cnf = disease_get_confidence();
 *     }
 *     disease_record_save(g_cross_count, cls, cnf, label);  // 存记录(互斥锁)
 *     bt_notify_disease(...);                                // 蓝牙上报
 *
 * ---- 第 2 层: 设备层 disease_inspect.c  disease_inspect_scan() -----------
 *   SCAN_TIMEOUT_MS = 10000 (10 秒)
 *     disease_inspect_init();                 // 未就绪则调 esp32_cam_init()
 *     ret = esp32_cam_capture(&result, 10000);// -> 下一层
 *     if (ret == OK)          { g_class = result.class_id; ... }
 *     else if (ret == ESP_TIMEOUT) { LOG_E("Capture timeout"); }
 *
 * ---- 第 3 层: 设备层 esp32_cam.c  esp32_cam_capture()  <-- 本函数 --------
 *     1) 清行缓冲   esp_line.len = 0; memset(...)
 *     2) 清脏信号量 while (xSemaphoreTake(sem, 0) == pdTRUE);
 *     3) 发命令     uart_send_str(&huart2, "C\n");
 *     4) 等回复     xSemaphoreTake(sem, pdMS_TO_TICKS(10000));   // <<< 卡在这, 让出 CPU
 *     5) 取 + 解析  parse_response(uart_line_get(&esp_line), result);
 *
 * ---- 第 4 层: 总线层 uart.c ----------------------------------------------
 *   发送方向 (同步/阻塞):
 *     uart_send_str(&huart2, "C\n")
 *       -> uart_send()
 *         -> HAL_UART_Transmit(&huart2, buf, 3, 100)
 *              忙等发完; 115200 8N1 下 3 字节约 260us
 *
 *   接收方向 (异步/中断) —— 这是"等"能被唤醒的原因:
 *     USART2 硬件收到 1 字节 (置 RXNE)
 *       -> USART2_IRQHandler()                    [Core/Src/stm32f4xx_it.c]
 *         -> HAL_UART_IRQHandler(&huart2)         [HAL]
 *           -> UART_Receive_IT()                  [HAL: DR 寄存器 -> l->rx_byte]
 *             -> HAL_UART_RxCpltCallback()        [uart.c: 你写的那个函数]
 *                 1. 按 g_lines[i]->huart == huart 找到 esp_line
 *                 2. 字节攒进 line[w]; 遇 '\n' -> full = w; w = 1 - w
 *                 3. xSemaphoreGiveFromISR(esp_line.sem, ...)   // <<< 把第 3 层唤醒
 *                 4. HAL_UART_Receive_IT(...)                   // 重新武装下一字节
 *                 5. portYIELD_FROM_ISR(...)                    // 中断退出立刻切任务
 *
 * ---- 醒来之后 -------------------------------------------------------------
 *   xSemaphoreTake 返回 pdTRUE
 *     -> uart_line_get(&esp_line)      取 line[full] 那片
 *     -> parse_response()              sscanf("%d,%d,%31[^\r\n]", ...)
 *         成功 -> return OK, 上层 disease_inspect_scan 把结果存进 g_class/g_confidence
 *         超时(10s 内没给信号量) -> Take 返回 pdFALSE -> return ESP_TIMEOUT(-2)
 *
 * ---- 三个必须记住的点 -----------------------------------------------------
 *   1) 二值信号量只能记 1 次 give。init 的 PONG、上一轮的残留行都会让它"已 give"
 *      -> 本次 Take 立刻成功 -> 读到旧数据。所以发命令前必须 while(Take(...,0)) 清账。
 *   2) 发送是阻塞的 (HAL_UART_Transmit 忙等), 接收是异步的 (中断 + 信号量)。
 *      所以"发"不会 sleep, "等"才会让出 CPU。
 *   3) ESP_TIMEOUT(-2) 和 ERROR(-1) 必须分开: 上层要能区分"没回"和"回错了"。
 * ========================================================================== */

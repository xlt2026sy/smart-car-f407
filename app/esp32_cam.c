#include "esp32_cam.h"
#define DBG_TAG "esp32_cam"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "uart.h"
#include <string.h>
#include <stdio.h>

static uart_line_t     esp_line;
static volatile int    esp_ready = 0;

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

int esp32_cam_init(void)
{
    if (esp_ready) return OK;

    if (uart_line_init(&esp_line, &huart2) != 0)
    {
        LOG_E("esp uart line init failed");
        return ERROR;
    }

    /* 等 ESP32 启动完成（摄像头初始化约 2s），丢弃启动输出 */
    vTaskDelay(pdMS_TO_TICKS(3000));
    esp_line.len = 0;
    memset(esp_line.line, 0, sizeof(esp_line.line));
    while (xSemaphoreTake(esp_line.sem, 0) == pdTRUE);

    /* Ping 验证 ESP32 在线 */
    uart_send_str(&huart2, "P\n");
    if (xSemaphoreTake(esp_line.sem, pdMS_TO_TICKS(2000)) == pdTRUE)
    {
        printf("[esp32 init] %s\r\n", uart_line_get(&esp_line));
    }
    /* 丢弃迟到的响应，避免残留信号量影响后续 capture */
    while (xSemaphoreTake(esp_line.sem, 0) == pdTRUE);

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

int esp32_cam_capture(struct disease_result *result, int32_t timeout_ms)
{
    if (!esp_ready || result == NULL)
    {
        LOG_E("ESP32-CAM not ready");
        return ERROR;
    }

    esp_line.len = 0;
    memset(esp_line.line, 0, sizeof(esp_line.line));

    /* 丢弃残留信号量（如 init 阶段迟到的 PONG） */
    while (xSemaphoreTake(esp_line.sem, 0) == pdTRUE);

    if (uart_send_str(&huart2, "C\n") != 0)
    {
        LOG_E("send CAPTURE failed");
        return ERROR;
    }

    if (xSemaphoreTake(esp_line.sem, pdMS_TO_TICKS(timeout_ms)) != pdTRUE)
    {
        LOG_E("ESP32-CAM response timeout");
        return ESP_TIMEOUT;
    }

    printf("[esp32 raw] %s\r\n", uart_line_get(&esp_line));
    return parse_response(uart_line_get(&esp_line), result);
}

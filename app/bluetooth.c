#include "bluetooth.h"
#define DBG_TAG "bt"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "uart.h"
#include "adc.h"
#include "motor.h"
#include "soil_moisture.h"
#include "rain_sensor.h"
#include "ds3231.h"
#include "disease_inspect.h"
#include "one_wire.h"
#include "auto_nav.h"
#include <string.h>

#define BT_ADC_CH       ADC_CHANNEL_6   /* PA6 电池电压 */
#define REFER_VOLTAGE   330             /* 3.30V, 单位 0.01V */
#define CONVERT_BITS    12

static uart_line_t bt_line;

/* SENSOR 命令的"立即补报"请求标志: bt_cmd 任务置位, bt_sensor 任务消费 */
static volatile uint8_t g_report_req = 0;

/* ==================== 初始化 ==================== */
int bt_init(void)
{
    if (bt_line.queue != NULL) return OK;

    if (uart_line_init(&bt_line, &huart3) != 0) {
        LOG_E("bluetooth uart line init failed");
        return ERROR;
    }

    g_report_req = 0;

    printf("[BT] Bluetooth ready on uart3 (9600)\r\n");
    LOG_I("Bluetooth ready on uart3 (9600)");
    return OK;
}

/* ==================== 发送 ==================== */
int bt_send_string(const char *str)
{
    if (str == NULL) return 0;
    if (uart_send_str(&huart3, str) != 0) return 0;
    return (int)strlen(str);
}

/* ==================== DS18B20 温度 ==================== */
static int ds18b20_read_raw(void)
{
    uint8_t tl, th;
    bus_rst(DS18B20_OW);
    if (!bus_ack(DS18B20_OW)) return -9999;
    bus_write_byte(DS18B20_OW, 0xCC);
    bus_write_byte(DS18B20_OW, 0x44);
    vTaskDelay(pdMS_TO_TICKS(750));
    bus_rst(DS18B20_OW);
    if (!bus_ack(DS18B20_OW)) return -9999;
    bus_write_byte(DS18B20_OW, 0xCC);
    bus_write_byte(DS18B20_OW, 0xBE);
    tl = bus_read_byte(DS18B20_OW);
    th = bus_read_byte(DS18B20_OW);
    return ((int)(int8_t)th << 8) | tl;
}

static int ds18b20_read_cC(void)
{
    int raw = ds18b20_read_raw();
    if (raw <= -999) return -999;
    return (raw * 10 + 8) / 16;  /* 0.1°C 单位 */
}

/* ==================== 电池电压 (cV) ==================== */
static int battery_read_cV(void)
{
    uint32_t val = adc_read(BT_ADC_CH);
    if (val == 0xFFFFFFFF) return -1;
    uint32_t vol = val * REFER_VOLTAGE / (1UL << CONVERT_BITS);
    return vol * 133 / 33 + 70;   /* cV */
}

/* ==================== 命令解析 ==================== */
/*
 * 注意: 本函数在 task_bt_cmd 上下文执行, 任何分支都不得阻塞。
 * 重活(拍照扫描)投递到 g_q_inspect 由 task_inspect 完成;
 * 传感器上报交给 task_bt_sensor 完成。
 */
static void bt_process_cmd(const char *cmd)
{
    if (strncmp(cmd, "FWD", 3) == 0) {
        motor_set_speed(50, 50);
        bt_send_string("$A,FWD,OK\n");
        LOG_I("BT cmd: forward");
    } else if (strncmp(cmd, "BACK", 4) == 0) {
        motor_set_speed(-40, -40);
        bt_send_string("$A,BACK,OK\n");
        LOG_I("BT cmd: backward");
    } else if (strncmp(cmd, "LEFT", 4) == 0) {
        motor_set_speed(-30, 30);
        bt_send_string("$A,LEFT,OK\n");
        LOG_I("BT cmd: left");
    } else if (strncmp(cmd, "RIGHT", 5) == 0) {
        motor_set_speed(30, -30);
        bt_send_string("$A,RIGHT,OK\n");
        LOG_I("BT cmd: right");
    } else if (strncmp(cmd, "STOP", 4) == 0) {
        motor_brake_all();
        bt_send_string("$A,STOP,OK\n");
        LOG_I("BT cmd: stop");
    } else if (strncmp(cmd, "SHOT", 4) == 0) {
        /* 只投递请求, 不在这里做 10 秒级的拍照扫描 */
        inspect_job_t job;
        job.cross_num = 0;   /* 0 = 手动触发 */
        if (xQueueSend(g_q_inspect, &job, 0) == pdPASS) {
            LOG_I("BT cmd: shot queued");
        } else {
            LOG_W("BT cmd: inspect queue full, shot dropped");
        }
    } else if (strncmp(cmd, "SENSOR", 6) == 0) {
        /* 只置请求标志, $S 由 task_bt_sensor 下一轮立即发出 */
        bt_request_sensor_report();
        LOG_I("BT cmd: sensor report requested");
    } else {
        bt_send_string("$A,?,NAK\n");
        LOG_W("BT unknown cmd: %s", cmd);
    }
}

/* ==================== 数据通知 ==================== */

/* 发送传感器数据: $S,温度x10,湿度%,电压cV,下雨
 */
void bt_notify_sensor(void)
{
    char buf[64];
    int temp = ds18b20_read_cC();
    int hum  = soil_moisture_read();
    int batt = battery_read_cV();
    int rain = rain_is_detected();

    if (temp <= -999) temp = 0;
    if (hum < 0) hum = 0;

    snprintf(buf, sizeof(buf), "$S,%d,%d,%d,%d\n", temp, hum, batt, rain);
    bt_send_string(buf);
}

/* 发送病害结果: $D,路口号,类别ID,置信度%,标签
 */
void bt_notify_disease(int cross_num, int class_id, int confidence, const char *label)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "$D,%d,%d,%d,%s\n",
             cross_num, class_id, confidence, label ? label : "?");
    bt_send_string(buf);
}

/* ==================== 任务 ==================== */

/* 请求 bt_sensor 下一轮立刻补报一次 (任意任务上下文可调用, 无阻塞) */
void bt_request_sensor_report(void)
{
    g_report_req = 1;
}

/* 传感器定期上报 (每 1 秒); 收到 SENSOR 请求时提前醒来立即上报 */
void task_bt_sensor(void *arg)
{
    int i;
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(2000));   /* 等传感器初始化 */

    for (;;) {
        bt_notify_sensor();

        /* 1s 周期切成 10 个 100ms 片, 便于响应 bt_request_sensor_report() */
        for (i = 0; i < 10; i++) {
            if (g_report_req != 0) break;
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        g_report_req = 0;
    }
}

/* 命令接收处理任务 */
void task_bt_cmd(void *arg)
{
    char line[UART_LINE_BUF_SIZE];
    (void)arg;

    for (;;) {
        if (uart_recv_line(&bt_line, line, sizeof(line), portMAX_DELAY) == 0) {
            bt_process_cmd(line);
        }
    }
}

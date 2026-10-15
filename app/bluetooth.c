#include "bluetooth.h"
#define DBG_TAG "bt"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "uart.h"
#include "adc.h"
#include "motor.h"
#include "soil_moisture.h"
#include "rain_sensor.h"
#include "ds3231.h"
#include "disease_inspect.h"
#include "one_wire.h"
#include <string.h>

#define BT_ADC_CH       ADC_CHANNEL_6   /* PA6 电池电压 */
#define REFER_VOLTAGE   330             /* 3.30V, 单位 0.01V */
#define CONVERT_BITS    12

static uart_line_t bt_line;

/* ==================== 初始化 ==================== */
int bt_init(void)
{
    if (bt_line.sem != NULL) return OK;

    if (uart_line_init(&bt_line, &huart3) != 0) {
        LOG_E("bluetooth uart line init failed");
        return ERROR;
    }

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
        disease_inspect_scan();
        int cls = disease_get_class();
        int cnf = disease_get_confidence();
        const char *names[] = {"HEALTHY", "SPOT", "BLIGHT", "VIRUS"};
        const char *label = (cls >= 0 && cls <= 3) ? names[cls] : "?";
        disease_record_save(0, cls, cnf, label);  /* 0 = 手动触发 */
        bt_notify_disease(0, cls, cnf, label);
    } else if (strncmp(cmd, "SENSOR", 6) == 0) {
        bt_notify_sensor();
    } else {
        bt_send_string("$A,?,NAK\n");
        LOG_W("BT unknown cmd: %s", cmd);
    }
}

/* ==================== 数据通知 ==================== */

/* 发送传感器数据: $S,温度x10,湿度%,电压cV,下雨\n */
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

/* 发送病害结果: $D,路口号,类别ID,置信度%,标签\n */
void bt_notify_disease(int cross_num, int class_id, int confidence, const char *label)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "$D,%d,%d,%d,%s\n",
             cross_num, class_id, confidence, label ? label : "?");
    bt_send_string(buf);
}

/* ==================== 任务 ==================== */

/* 传感器定期上报 (每 1 秒) */
static void bt_sensor_task(void *parameter)
{
    (void)parameter;
    vTaskDelay(pdMS_TO_TICKS(2000));   /* 等传感器初始化 */

    for (;;) {
        bt_notify_sensor();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/* 命令接收处理任务 */
static void bt_cmd_task(void *parameter)
{
    (void)parameter;

    for (;;) {
        if (xSemaphoreTake(bt_line.sem, portMAX_DELAY) == pdTRUE) {
            bt_process_cmd(uart_line_get(&bt_line));
        }
    }
}

/* 蓝牙总启动 */
int bt_start(void)
{
    static int started = 0;
    if (started) return OK;
    started = 1;

    if (bt_init() != OK) return ERROR;

    if (xTaskCreate(bt_sensor_task, "bt_sensor", 512, NULL, 2, NULL) != pdPASS)
        return ERROR;
    if (xTaskCreate(bt_cmd_task, "bt_cmd", 512, NULL, 3, NULL) != pdPASS)
        return ERROR;

    LOG_I("Bluetooth started");
    return OK;
}

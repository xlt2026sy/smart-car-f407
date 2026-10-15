#include "app_main.h"
#define DBG_TAG "main"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"

#ifdef UART_TEST_MODE
#include "uart_test.h"
#else
#include "oled.h"
#include "bluetooth.h"
#include "irrigation.h"
#include "auto_nav.h"
#endif

/*
 * 任务优先级方案 (数值越大优先级越高, 需 < configMAX_PRIORITIES):
 *   auto_nav    5  — 循迹/避障实时控制循环 (最高)
 *   oled        4  — 显示刷新
 *   bt_cmd      3  — 遥控命令响应 (bluetooth.c 内部创建)
 *   bt_sensor   2  — 传感器上报   (bluetooth.c 内部创建)
 *   irrigation  1  — 慢速滴灌状态机 (irrigation.c 内部创建)
 */
#define PRIO_AUTO_NAV  5
#define PRIO_OLED      4

static void oled_thread_entry(void *parameter)
{
    (void)parameter;
    oled_display();
    for (;;) {
        oled_refresh_values();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void app_start(void)
{
#ifdef UART_TEST_MODE
    /* 测试版本：只跑回显任务，不启动业务模块，保持 USART1 通道干净 */
    uart_test_start();
#else
    LOG_I("Smart Car - Full System Starting (FreeRTOS)");

    /* OLED 显示 (2 页轮播: 传感器/病害) */
    xTaskCreate(oled_thread_entry, "oled", 512, NULL, PRIO_OLED, NULL);

    /* 蓝牙: 传感器上报 + 遥控命令 (内部创建 bt_sensor / bt_cmd 任务) */
    bt_start();

    /* 自动灌溉: 土壤湿度 + 雨滴检测 -> 水泵 (内部创建 irrigation 任务) */
    irrigation_start();

    /* 导航: 循迹 + 十字巡检 + 避障 (主控任务) */
    vTaskDelay(pdMS_TO_TICKS(500));
    xTaskCreate(auto_nav_thread_entry, "auto_nav", 1024, NULL, PRIO_AUTO_NAV, NULL);

    LOG_I("All systems started");
#endif
}

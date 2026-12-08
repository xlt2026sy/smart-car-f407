#include "app_main.h"
#define DBG_TAG "main"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "oled.h"

#ifdef UART_TEST_MODE
#include "uart_test.h"
#else
#include "bluetooth.h"
#include "irrigation.h"
#include "auto_nav.h"
#endif

/*
 * 任务优先级方案 (数值越大优先级越高, 必须 < configMAX_PRIORITIES = 7):
 *   nav            5  — 循迹/避障实时控制循环 (15ms 周期, 最高)
 *   bt_cmd         3  — 遥控命令响应 (有人发命令才动)
 *   inspect        2  — 十字路口巡检 (拍照 + 识别, 会阻塞等结果)
 *   bt_sensor      2  — 传感器定时上报
 *   housekeeping   1  — 滴灌状态机 + OLED 刷新 (1s 周期, 最低)
 *
 * 任务创建策略: 全部集中在 app_start() 里 —— 各 app 模块的 *_init() 只做
 * 驱动/外设初始化, 不再各自建任务, 这样"谁建了什么任务、失败在哪"只有一处可查。
 */
#define PRIO_NAV            5
#define PRIO_BT_CMD         3
#define PRIO_INSPECT        2
#define PRIO_BT_SENSOR      2
#define PRIO_HOUSEKEEPING   1

/* 栈深度单位 = word (4 字节), 合计 nav512 + btcmd512 + insp1024 + btsen512 + hk512 = 3072 word */
#define STK_NAV             512
#define STK_BT_CMD          512
#define STK_INSPECT         1024
#define STK_BT_SENSOR       512
#define STK_HOUSEKEEPING    512

/* 巡检任务队列 (nav -> inspect), 深度 4; 由 app_start() 创建, 失败为 NULL */
QueueHandle_t g_q_inspect = NULL;

/*
 * 慢速公共任务: 滴灌状态机 + OLED 刷新, 1s 一轮。
 * 这两件事都是"慢且不许阻塞别人"的活, 合成一个任务省 512 word 栈。
 * irrigation_step() 内部禁止 vTaskDelay, 所以节拍由这里的 vTaskDelay 提供。
 */
static void task_housekeeping(void *arg)
{
    (void)arg;

    oled_display();   /* 上电首屏只刷一次, 之后只刷数值区 */

    for (;;) {
        irrigation_step();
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
    UBaseType_t fail = 0;
    BaseType_t  rc;

    LOG_I("Smart Car - Full System Starting (FreeRTOS)");

    /* ---- 1. IPC: 巡检队列 (nav 生产 / inspect 消费) ---- */
    g_q_inspect = xQueueCreate(4, sizeof(inspect_job_t));
    if (g_q_inspect == NULL) {
        LOG_E("xQueueCreate(g_q_inspect) 失败, 剩余堆 = %u 字节",
              (unsigned)xPortGetFreeHeapSize());
        fail++;
    }

    /* ---- 2. 模块初始化 (只初始化硬件, 不建任务) ---- */
    if (bt_init() != OK) {
        LOG_E("bt_init() 失败");
        fail++;
    }
    if (irrigation_init() != OK) {
        LOG_E("irrigation_init() 失败");
        fail++;
    }

    /* ---- 3. 任务创建: 全系统唯一创建点 ---- */
    /* housekeeping 先起: OLED 首屏要在其它任务刷日志前先出画面 */
    rc = xTaskCreate(task_housekeeping, "hk", STK_HOUSEKEEPING, NULL, PRIO_HOUSEKEEPING, NULL);
    if (rc != pdPASS) {
        LOG_E("xTaskCreate(hk) 失败 rc=%d, 剩余堆 = %u 字节", (int)rc, (unsigned)xPortGetFreeHeapSize());
        fail++;
    }

    rc = xTaskCreate(task_bt_cmd, "btcmd", STK_BT_CMD, NULL, PRIO_BT_CMD, NULL);
    if (rc != pdPASS) {
        LOG_E("xTaskCreate(btcmd) 失败 rc=%d, 剩余堆 = %u 字节", (int)rc, (unsigned)xPortGetFreeHeapSize());
        fail++;
    }

    /* 消费者先于生产者: btsen / insp 起来后再起 nav, 队列不会无人取 */
    rc = xTaskCreate(task_bt_sensor, "btsen", STK_BT_SENSOR, NULL, PRIO_BT_SENSOR, NULL);
    if (rc != pdPASS) {
        LOG_E("xTaskCreate(btsen) 失败 rc=%d, 剩余堆 = %u 字节", (int)rc, (unsigned)xPortGetFreeHeapSize());
        fail++;
    }

    rc = xTaskCreate(task_inspect, "insp", STK_INSPECT, NULL, PRIO_INSPECT, NULL);
    if (rc != pdPASS) {
        LOG_E("xTaskCreate(insp) 失败 rc=%d, 剩余堆 = %u 字节", (int)rc, (unsigned)xPortGetFreeHeapSize());
        fail++;
    }

    /*
     * 导航任务最后起, 并刻意晚 500ms: 等 OLED 首屏、蓝牙/传感器、滴灌初始化都
     * 稳定下来再让电机闭环跑起来, 避免上电瞬间外设未就绪就发车。
     * 这个 vTaskDelay 发生在 defaultTask 里 (优先级 3), 其间 1/2 号优先级的
     * housekeeping / btsen / insp 会正常被调度, 不影响系统启动。
     */
    vTaskDelay(pdMS_TO_TICKS(500));

    rc = xTaskCreate(task_nav, "nav", STK_NAV, NULL, PRIO_NAV, NULL);
    if (rc != pdPASS) {
        LOG_E("xTaskCreate(nav) 失败 rc=%d, 剩余堆 = %u 字节", (int)rc, (unsigned)xPortGetFreeHeapSize());
        fail++;
    }

    if (fail == 0) {
        LOG_I("All systems started, free heap = %u / %u bytes",
              (unsigned)xPortGetFreeHeapSize(), (unsigned)configTOTAL_HEAP_SIZE);
    } else {
        LOG_E("%u 处创建/初始化失败, free heap = %u / %u bytes",
              (unsigned)fail, (unsigned)xPortGetFreeHeapSize(), (unsigned)configTOTAL_HEAP_SIZE);
    }
#endif
}

/* ==================== FreeRTOS 钩子 ==================== */
/*
 * 栈溢出: configCHECK_FOR_STACK_OVERFLOW = 2 时, 内核在每次任务切换前后检查
 * 栈尾哨兵是否被踩, 命中就调这里。此时栈已经不可信, 只打印任务名然后停住,
 * 让调试器能抓到现场 (能打印出任务名说明 UART 那几层还没被踩坏)。
 */
void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    LOG_E("!!! STACK OVERFLOW: task \"%s\" !!!", (pcTaskName != NULL) ? pcTaskName : "?");
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

/*
 * 堆分配失败: configUSE_MALLOC_FAILED_HOOK = 1 时, pvPortMalloc 返回 NULL
 * 前会调这里。堆耗尽后系统已经不可用, 同样打印后停住。
 */
void vApplicationMallocFailedHook(void)
{
    LOG_E("!!! MALLOC FAILED: FreeRTOS heap exhausted, free = %u bytes !!!",
          (unsigned)xPortGetFreeHeapSize());
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

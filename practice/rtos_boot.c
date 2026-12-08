/* ============================================================
 * FreeRTOS 启动骨架 (练习用, 不参与编译)
 *
 * 正式工程里这些代码是分散的:
 *   app/app_main.c      app_start() / oled_thread_entry
 *   app/bluetooth.c     bt_sensor_task / bt_cmd_task
 *   app/irrigation.c    irrigation_thread_entry
 *   app/auto_nav.c      auto_nav_thread_entry
 *
 * 这里集中抄一遍, 只为看清:
 *   全系统有几个任务、各自优先级多少、栈开多大
 * ============================================================ */
#include "FreeRTOS.h"
#include "task.h"

/* 优先级: 数值越大越实时 (和直觉相反) */
#define PRIO_AUTO_NAV    5
#define PRIO_OLED        4
#define PRIO_BT_CMD      3
#define PRIO_BT_SENSOR   2
#define PRIO_IRRIGATION  1

/* ==================== 任务壳 ==================== */

/* 范例: 高优先级控制环, 周期 10ms
 * 任务必须是死循环, 而且循环里必须有"让出 CPU"的点 (vTaskDelay / 等信号量)
 * 否则它会把 CPU 占死, 低优先级任务永远跑不到 */
static void auto_nav_task(void *arg)
{
    (void)arg;                          /* 参数不用, 消警告 */

    for (;;) {
        /* TODO: 循迹 / 避障 / 状态机 */
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void oled_task(void *arg)
{
    (void)arg;
    for (;;) {
        /* TODO: 刷新 OLED */
        /* TODO: 加上 1s 的 vTaskDelay —— 不加会饿死 irrigation(优先级1) */
    }
}

static void bt_cmd_task(void *arg)
{
    (void)arg;
    for (;;) {
        /* TODO: 等蓝牙命令 (以后会用信号量阻塞, 现在先 vTaskDelay 20ms) */
    }
}

static void bt_sensor_task(void *arg)
{
    (void)arg;
    for (;;) {
        /* TODO: 上报传感器 + vTaskDelay(2000) */
    }
}

static void irrigation_task(void *arg)
{
    (void)arg;
    for (;;) {
        /* TODO: 滴灌状态机 + vTaskDelay(500) */
    }
}

/* ==================== 启动入口 ==================== */
/* 正式工程: app/app_main.c 的 app_start()
 * 由 freertos.c 的 StartDefaultTask() 调用 (defaultTask 只是个"启动器") */
void app_start(void)
{
    /* xTaskCreate( 函数, "名字", 栈(word), 参数, 优先级, 句柄 )
     * 栈单位是 word = 4 字节: 1024 -> 4KB */
    xTaskCreate(auto_nav_task, "auto_nav", 1024, NULL, PRIO_AUTO_NAV, NULL);

    /* TODO: 再建 4 个
     *   oled        512  PRIO_OLED
     *   bt_cmd      512  PRIO_BT_CMD
     *   bt_sensor   512  PRIO_BT_SENSOR
     *   irrigation  512  PRIO_IRRIGATION
     * 提示: 建任务的先后顺序不影响调度, 调度器只看优先级
     */
    xTaskCreate(oled_task,"oled", 512, NULL, PRIO_OLED, NULL);
    xTaskCreate(bt_cmd_task,"bt_cmd",512, NULL, PRIO_BT_CMD, NULL);
    xTaskCreate(bt_sensor_task,"bt_sensor",512, NULL, PRIO_BT_SENSOR, NULL);
    xTaskCreate(irrigation_task,"irrigation",512, NULL, PRIO_IRRIGATION, NULL);
}

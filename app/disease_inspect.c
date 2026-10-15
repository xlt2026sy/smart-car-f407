#include "disease_inspect.h"
#define DBG_TAG "disease"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "esp32_cam.h"
#include <string.h>

#define SCAN_TIMEOUT_MS  10000

static int g_class      = -1;
static int g_confidence = 0;
static int g_running    = 0;

/* 巡检记录数组 */
struct inspect_record g_inspect_records[MAX_INSPECT_RECORDS];
int g_inspect_record_count = 0;

/* 保护巡检记录：auto_nav 与 bt_cmd 两个任务可能并发写入 */
static SemaphoreHandle_t g_records_mutex = NULL;

static void records_mutex_init(void)
{
    if (g_records_mutex == NULL)
        g_records_mutex = xSemaphoreCreateMutex();
}

int disease_inspect_init(void)
{
    if (esp32_cam_is_ready()) return OK;
    LOG_I("Init ESP32-CAM...");
    return esp32_cam_init();
}

int disease_inspect_scan(void)
{
    struct disease_result result;

    if (disease_inspect_init() != OK) {
        LOG_E("ESP32-CAM not ready");
        return ERROR;
    }

    LOG_I("Capturing...");
    int ret = esp32_cam_capture(&result, SCAN_TIMEOUT_MS);
    if (ret == OK) {
        g_class      = result.class_id;
        g_confidence = result.confidence;
        LOG_I("Result: class=%d conf=%d%% label=%s",
              g_class, g_confidence, result.label);
    } else if (ret == ESP_TIMEOUT) {
        LOG_E("Capture timeout");
    } else {
        LOG_E("Capture error");
    }
    return ret;
}

int disease_get_class(void)      { return g_class; }
int disease_get_confidence(void) { return g_confidence; }

/* ---- 巡检记录 ---- */
void disease_record_save(int cross_num, int class_id, int confidence, const char *label)
{
    records_mutex_init();
    if (g_records_mutex == NULL) return;

    xSemaphoreTake(g_records_mutex, portMAX_DELAY);

    if (g_inspect_record_count >= MAX_INSPECT_RECORDS) {
        xSemaphoreGive(g_records_mutex);
        return;
    }

    struct inspect_record *rec = &g_inspect_records[g_inspect_record_count];
    rec->cross_num  = cross_num;
    rec->class_id   = class_id;
    rec->confidence = confidence;
    strncpy(rec->label, label ? label : "?", sizeof(rec->label) - 1);
    rec->label[sizeof(rec->label) - 1] = '\0';
    g_inspect_record_count++;

    xSemaphoreGive(g_records_mutex);

    LOG_I("Record #%d saved: cross=%d %s %d%%",
          g_inspect_record_count, cross_num, rec->label, confidence);
}

int disease_record_count(void)
{
    int n;
    records_mutex_init();
    if (g_records_mutex == NULL) return 0;

    xSemaphoreTake(g_records_mutex, portMAX_DELAY);
    n = g_inspect_record_count;
    xSemaphoreGive(g_records_mutex);
    return n;
}

/* ---- 定期巡检任务 (由 disease_inspect_start 启动, 每 30s) ---- */
static void disease_task_entry(void *parameter)
{
    (void)parameter;
    disease_inspect_init();
    while (g_running) {
        disease_inspect_scan();
        vTaskDelay(pdMS_TO_TICKS(30000));
    }
}

void disease_inspect_start(void)
{
    if (g_running) return;
    g_running = 1;

    if (xTaskCreate(disease_task_entry, "disease", 512, NULL, 2, NULL) != pdPASS)
        g_running = 0;
}

/*
 * auto_nav.c — 融合导航: 白线循迹 + 扫描式避障 + 十字路口巡检拍照
 *
 * 状态机:
 *   NAV_TRACKING      → 正常循迹, 检测障碍物和十字
 *   NAV_CROSS_DETECT  → 进入十字, 巡检点则停车拍照
 *   NAV_CROSS_PASSING → 通过十字, 等传感器恢复正常后重新布防
 *   NAV_AVOIDING      → 扫描避障, 选最大空间方向逃离, 再找回线
 *
 * 扫描式避障: 旋转车身测 5 个方向距离, 选最远的走
 * 十字检测: 检测到三路全黑 → 立刻刹停 → 停稳后读 3 次确认 → 拍照/通过
 */
#include "auto_nav.h"
#define DBG_TAG "auto_nav"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "tracking.h"
#include "motor.h"
#include "disease_inspect.h"
#include "esp32_cam.h"
#include "servo.h"
#include "soil_moisture.h"
#include "buzzer.h"
#include "bluetooth.h"
#include "led_indicator.h"

/* ---- 巡检点配置 (0 个 = 所有路口都停) ---- */
int g_inspect_points[NAV_MAX_INSPECT_PTS] = {0};
int g_inspect_point_count = 0;

/* ---- 导航状态 ---- */
enum nav_state {
    NAV_TRACKING,
    NAV_CROSS_DETECT,
    NAV_CROSS_PASSING,
    NAV_AVOIDING
};

static int g_state = NAV_TRACKING;
static int g_cross_count = 0;       /* 已过的十字路口总数 */
static int g_inspect_done = 0;      /* 当前巡检点是否已拍照 */

/* ==================== 超声波 GPIO 初始化 ==================== */
static void ultrasonic_init(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin   = ULTRA_TRIG_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(ULTRA_TRIG_PORT, &gpio);
    HAL_GPIO_WritePin(ULTRA_TRIG_PORT, ULTRA_TRIG_PIN, GPIO_PIN_RESET);

    gpio.Pin  = ULTRA_ECHO_PIN;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(ULTRA_ECHO_PORT, &gpio);
}

/* ==================== 超声波 ==================== */
static int ultrasonic_read_mm(void)
{
    uint32_t start, end, timeout;

    HAL_GPIO_WritePin(ULTRA_TRIG_PORT, ULTRA_TRIG_PIN, GPIO_PIN_SET);
    delay_us(10);
    HAL_GPIO_WritePin(ULTRA_TRIG_PORT, ULTRA_TRIG_PIN, GPIO_PIN_RESET);

    timeout = 0;
    while (HAL_GPIO_ReadPin(ULTRA_ECHO_PORT, ULTRA_ECHO_PIN) == GPIO_PIN_RESET) {
        if (++timeout > 50000) return 9999;
        delay_us(1);
    }

    start = DWT->CYCCNT;
    timeout = 0;
    while (HAL_GPIO_ReadPin(ULTRA_ECHO_PORT, ULTRA_ECHO_PIN) == GPIO_PIN_SET) {
        if (++timeout > 50000) return 9999;
    }
    end = DWT->CYCCNT;

    uint32_t us = (end - start) / (SystemCoreClock / 1000000);
    return (us * 17) / 100;
}

/* ==================== 传感器预处理 ==================== */
/* tracking_read() 原始值: 白线=LOW(0) 黑底=HIGH(1), XOR 0x07 取反后白线=1 黑底=0 */
static uint8_t read_sensors(void)
{
    uint8_t raw = tracking_read();
#if NAV_LINE_BLACK
    return raw ^ 0x07;  /* 三路全部取反 */
#else
    return raw;
#endif
}

static int is_cross(uint8_t s)
{
    return (s == (TRACK_LEFT | TRACK_MIDDLE | TRACK_RIGHT));  /* 三路全白 = 十字 */
}

static int is_lost(uint8_t s)
{
    return (s == 0x00);  /* 三路全黑 = 丢线 */
}

/* ==================== 判断是否巡检点 ==================== */
static int is_inspect_point(void)
{
    /* count=0 → 所有路口都巡检 */
    if (g_inspect_point_count == 0) return 1;

    int i;
    for (i = 0; i < g_inspect_point_count; i++) {
        if (g_inspect_points[i] == g_cross_count) return 1;
    }
    return 0;
}

/* ==================== 扫描式避障 ==================== */
/*
 * 旋转车身，在 5 个方向测量距离，选空间最大的方向逃离。
 * 扫描范围: 左 90° → 右 90°，均匀分 NAV_SCAN_STEPS 步。
 * 方向编号: 0=最左, (STEPS-1)/2=正中, STEPS-1=最右
 */
static void avoid_scanning(void)
{
    int dist[NAV_SCAN_STEPS];
    int max_dist = 0;
    int best_dir = (NAV_SCAN_STEPS - 1) / 2;  /* 默认朝前 */
    int i, step;

    LOG_I("=== Scanning obstacle avoidance ===");

    motor_brake_all();
    vTaskDelay(pdMS_TO_TICKS(100));

    /* 1. 先转到最左边 (左转 ~90°) */
    motor_set_speed(-NAV_SCAN_SPEED, NAV_SCAN_SPEED);
    vTaskDelay(pdMS_TO_TICKS(NAV_SCAN_ANGLE_MS * (NAV_SCAN_STEPS / 2)));

    /* 2. 从左到右扫描，记录每步距离 */
    motor_set_speed(NAV_SCAN_SPEED, -NAV_SCAN_SPEED);  /* 右转 */
    for (i = 0; i < NAV_SCAN_STEPS; i++) {
        /* 短转一步 */
        if (i > 0) {
            vTaskDelay(pdMS_TO_TICKS(NAV_SCAN_ANGLE_MS));
        }

        /* 停下来测距 (避免旋转中测不准) */
        motor_brake_all();
        vTaskDelay(pdMS_TO_TICKS(60));

        dist[i] = ultrasonic_read_mm();
        /* 多次取最大值，减少偶然误差 */
        for (step = 0; step < 2; step++) {
            vTaskDelay(pdMS_TO_TICKS(40));
            int d = ultrasonic_read_mm();
            if (d > dist[i]) dist[i] = d;
        }

        LOG_D("  scan[%d] = %d mm", i, dist[i]);

        if (dist[i] > max_dist) {
            max_dist = dist[i];
            best_dir = i;
        }

        /* 恢复右转 */
        if (i < NAV_SCAN_STEPS - 1) {
            motor_set_speed(NAV_SCAN_SPEED, -NAV_SCAN_SPEED);
        }
    }

    motor_brake_all();
    vTaskDelay(pdMS_TO_TICKS(100));

    LOG_I("Best direction: %d, distance: %d mm", best_dir, max_dist);

    /* 3. 转到最佳方向 (best_dir 偏离中心的角度) */
    {
        int center = (NAV_SCAN_STEPS - 1) / 2;
        int offset = best_dir - center;  /* 负=偏左, 正=偏右, 0=正中 */

        if (offset < 0) {
            /* 左转 */
            motor_set_speed(-NAV_SCAN_SPEED, NAV_SCAN_SPEED);
            vTaskDelay(pdMS_TO_TICKS(NAV_SCAN_ANGLE_MS * (-offset)));
        } else if (offset > 0) {
            /* 右转 */
            motor_set_speed(NAV_SCAN_SPEED, -NAV_SCAN_SPEED);
            vTaskDelay(pdMS_TO_TICKS(NAV_SCAN_ANGLE_MS * offset));
        }
        motor_brake_all();
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    /* 4. 朝开阔方向前进，同时搜寻线 */
    LOG_I("Escape forward, searching for line...");
    {
        int timeout = 0;
        int found = 0;

        motor_set_speed(NAV_ESCAPE_SPEED, NAV_ESCAPE_SPEED);

        while (timeout < 300) {  /* ~4.5s max */
            uint8_t s = read_sensors();
            if (!is_lost(s) && !is_cross(s)) {
                found = 1;
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(TRACK_LOOP_DELAY_MS));
            timeout++;
        }

        motor_brake_all();

        if (found) {
            LOG_I("Line found, resume tracking");
        } else {
            LOG_W("Line NOT found after escape, will retry tracking");
        }
    }
}

/* ==================== 十字路口处理 ==================== */
/*
 * 在巡检点停车拍照，阻塞等待 ESP32-CAM 返回结果。
 * 结果自动更新到 OLED (OLED 任务每秒刷新)。
 */
static void do_inspection(void)
{
    LOG_I(">>> INSPECTION at cross #%d <<<", g_cross_count);

    motor_brake_all();
    vTaskDelay(pdMS_TO_TICKS(200));

    /* 土壤湿度测量: 舵机压探头 → 读数 → 抬起 */
    servo_down();
    vTaskDelay(pdMS_TO_TICKS(500));
    int soil = soil_moisture_read();
    servo_up();

    /* 病害拍照 (ESP32 没就绪则跳过，避免超时卡住) */
    int cls = -1;
    int cnf = 0;
    if (esp32_cam_is_ready()) {
        disease_inspect_scan();
        cls = disease_get_class();
        cnf = disease_get_confidence();
    } else {
        LOG_W("ESP32-CAM not ready, skip capture");
    }
    const char *names[] = {"HEALTHY", "SPOT", "BLIGHT", "VIRUS"};
    const char *label = (cls >= 0 && cls <= 3) ? names[cls] : "?";

    disease_record_save(g_cross_count, cls, cnf, label);
    bt_notify_disease(g_cross_count, cls, cnf, label);

    printf("\n");
    printf("  ===== Inspection Point #%d =====\n", g_cross_count);
    printf("  Soil:       %d%%\n", soil);
    printf("  Class:      %d (%s)\n", cls, label);
    printf("  Confidence: %d%%\n", cnf);
    printf("  =================================\n\n");

    g_inspect_done = 1;
}

/* ==================== 比例循迹 (P 控制, 白线黑底, 中+右两路) ==================== */
static int calc_error(uint8_t s)
{
    switch (s) {
    case TRACK_MIDDLE:                           return 0;   /* 正中, 直行 */
    case TRACK_LEFT  | TRACK_MIDDLE:             return -1;  /* 偏左, 微左转 */
    case TRACK_LEFT:                             return -2;  /* 极左, 强左转 */
    case TRACK_MIDDLE | TRACK_RIGHT:             return 1;   /* 偏右, 微右转 */
    case TRACK_RIGHT:                            return 2;   /* 极右, 强右转 */
    case TRACK_LEFT  | TRACK_RIGHT:              return 0;   /* 左右白(T字口), 直行 */
    default:                                     return 99;  /* 丢线 */
    }
}

static void do_tracking(uint8_t s, uint8_t *last_s)
{
    int error = calc_error(s);

    /* 丢线 → 停车 */
    if (error == 99) {
        motor_brake_all();
        return;
    }

    *last_s = s;

    /* P 控制: error负(线偏左)→左轮减速右转加速→左转 */
    int correction = TRACK_KP * error;
    int left  = TRACK_BASE_SPEED + correction;
    int right = TRACK_BASE_SPEED - correction;

    if      (left  >  TRACK_SPEED_MAX) left  =  TRACK_SPEED_MAX;
    else if (left  < -TRACK_SPEED_MAX) left  = -TRACK_SPEED_MAX;
    if      (right >  TRACK_SPEED_MAX) right =  TRACK_SPEED_MAX;
    else if (right < -TRACK_SPEED_MAX) right = -TRACK_SPEED_MAX;

    if      (left  > 0 && left  <  TRACK_SPEED_MIN) left  =  TRACK_SPEED_MIN;
    else if (left  < 0 && left  > -TRACK_SPEED_MIN) left  = -TRACK_SPEED_MIN;
    if      (right > 0 && right <  TRACK_SPEED_MIN) right =  TRACK_SPEED_MIN;
    else if (right < 0 && right > -TRACK_SPEED_MIN) right = -TRACK_SPEED_MIN;

    motor_set_speed(left, right);

    /* 转向指示灯 */
    if (left < right)      { led_left_on();  led_right_off(); }
    else if (right < left) { led_right_on(); led_left_off();  }
    else                   { led_all_off(); }
}

/* ==================== 主线程 ==================== */
void auto_nav_thread_entry(void *parameter)
{
    uint8_t s, last_s = 0;
    TickType_t cross_pass_start = 0;
    (void)parameter;

    dwt_init();
    tracking_init();
    motor_init();
    buzzer_init();
    servo_init();
    led_init();
    ultrasonic_init();

    disease_inspect_init();

    g_state          = NAV_TRACKING;
    g_cross_count    = 0;
    g_inspect_done   = 0;
    last_s           = 0;
    cross_pass_start = 0;

    motor_brake_all();

    LOG_I("Auto-nav started (P control, M+R only)");
    LOG_I("Mode: %s line, inspect points: %d",
          NAV_LINE_BLACK ? "BLACK" : "WHITE", g_inspect_point_count);

    while (1)
    {
        /* ==== 超声波避障检测 (所有状态下都要检查) ==== */
        int dist = ultrasonic_read_mm();
        if (dist > 0 && dist < OBSTACLE_DISTANCE && g_state != NAV_AVOIDING) {
            LOG_I("Obstacle at %d mm (< %d), enter avoid mode", dist, OBSTACLE_DISTANCE);
            motor_brake_all();
            if (dist < 150) buzzer_alarm_start();
            else           buzzer_warning();
            g_state = NAV_AVOIDING;
        }

        /* ==== 状态机 ==== */
        switch (g_state) {

        /* ---- 正常循迹 ---- */
        case NAV_TRACKING:
            s = read_sensors();
            LOG_D("TRACK: L=%d M=%d R=%d  dist=%d  cross_count=%d",
                  !!(s & TRACK_LEFT), !!(s & TRACK_MIDDLE), !!(s & TRACK_RIGHT),
                  dist, g_cross_count);

            /* 十字检测: 检测到 → 立刻刹停 → 停稳后取 N 次确认 */
            if (is_cross(s)) {
                motor_brake_all();          /* 立刻刹停 */
                vTaskDelay(pdMS_TO_TICKS(100));  /* 等车停稳 + 传感器稳定 */

                /* 停稳后读 NAV_CROSS_DEBOUNCE 次，全部确认才判定十字 */
                int confirm = 0;
                for (int i = 0; i < NAV_CROSS_DEBOUNCE; i++) {
                    vTaskDelay(pdMS_TO_TICKS(20));
                    if (is_cross(read_sensors())) confirm++;
                }

                if (confirm == NAV_CROSS_DEBOUNCE) {
                    g_cross_count++;
                    g_inspect_done = 0;
                    g_state = NAV_CROSS_DETECT;
                    LOG_I("Cross #%d confirmed", g_cross_count);
                    break;
                }
                /* 否则是误判，继续循迹 */
                LOG_D("False cross, resume");
            }

            /* 正常循迹 */
            do_tracking(s, &last_s);
            break;

        /* ---- 刚检测到十字 ---- */
        case NAV_CROSS_DETECT:
            /* 如果是巡检点且还没拍过照 */
            if (is_inspect_point() && !g_inspect_done) {
                do_inspection();
            }

            /* 不管是不是巡检点，都直行通过十字 */
            motor_set_speed(TRACK_SPEED_FAST, TRACK_SPEED_FAST);
            cross_pass_start = xTaskGetTickCount();
            g_state = NAV_CROSS_PASSING;
            LOG_D("Cross #%d: passing through", g_cross_count);
            break;

        /* ---- 正在通过十字 ---- */
        case NAV_CROSS_PASSING:
            s = read_sensors();

            /* 保持直行直到离开十字区域 */
            motor_set_speed(TRACK_SPEED_FAST, TRACK_SPEED_FAST);

            /* 离开十字 + 过了最小通过时间 → 回到循迹 */
            if (!is_cross(s) &&
                (xTaskGetTickCount() - cross_pass_start) > pdMS_TO_TICKS(NAV_CROSS_PASS_MS)) {
                g_state = NAV_TRACKING;
                last_s = 0;
                LOG_D("Cross #%d: passed, back to tracking", g_cross_count);
            }
            break;

        /* ---- 扫描避障 ---- */
        case NAV_AVOIDING:
            avoid_scanning();

            /* 避障完成后回到循迹，重置状态 */
            buzzer_alarm_stop();
            buzzer_off();
            g_state = NAV_TRACKING;
            last_s = 0;
            LOG_I("Avoid done, back to tracking");
            break;

        } /* end switch */

        vTaskDelay(pdMS_TO_TICKS(TRACK_LOOP_DELAY_MS));
    }
}

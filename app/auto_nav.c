/*
 * auto_nav.c — 融合导航: 白线循迹 + 扫描式避障 + 十字路口巡检拍照
 *
 * 任务划分:
 *   task_nav     — 15ms 硬节拍: 循迹/避障/十字判定, 循环体内每次等待都有硬上限, 单轮 < 15ms
 *   task_inspect — 巡检执行体: 舵机下压→土壤→抬起→拍照→存记录→蓝牙, 由 g_q_inspect 驱动
 *
 * 状态机:
 *   NAV_TRACKING      → 正常循迹, 检测障碍物和十字 (十字确认跨轮累加, 单轮不等待)
 *   NAV_CROSS_DETECT  → 投递巡检作业 (0 超时, 不阻塞) 后继续直行通过十字
 *   NAV_CROSS_PASSING → 通过十字, 等传感器恢复正常后重新布防
 *   NAV_AVOIDING      → 扫描避障, 跨轮相位机 (每轮只推进一步)
 *
 * 扫描式避障: 旋转车身测 5 个方向距离, 选最远的走
 * 十字检测: 检测到三路全黑 → 当轮刹停 → 后续轮次累加确认 → 投递巡检/通过
 */
#include "auto_nav.h"
#define DBG_TAG "auto_nav"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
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

/* ---- 超声波有界轮询参数 ---- */
/*
 * 单段等待预算 6000us: HC-SR04 量程 1m 时回波宽度 = 2*1000mm/343m/s ≈ 5.83ms,
 * 取 6000us 作为"等 ECHO 变高"和"等 ECHO 变低"各自的硬上限 (≈1m 量程)。
 */
#define ULTRA_BOUNDED_WAIT_US   6000
/*
 * 循环次数上限: while 体内一次 HAL_GPIO_ReadPin 调用 + 计数 + DWT 读,
 * 168MHz 下按最慢约 5 次/us 估算, 6000us*5 = 30000 次。
 * 循环同时用 DWT 绝对时间上限保护, 实际耗时取二者中先到者。
 */
#define ULTRA_WAIT_LOOP_MAX     (ULTRA_BOUNDED_WAIT_US * 5)

/* ---- 导航状态 ---- */
enum nav_state {
    NAV_TRACKING,
    NAV_CROSS_DETECT,
    NAV_WAIT_INSPECT,   /* 巡检点停车: 跨轮轮询等 inspect 完成任务 */
    NAV_CROSS_PASSING,
    NAV_AVOIDING
};

/* ---- 扫描避障跨轮相位 ---- */
enum avoid_phase {
    AV_IDLE = 0,
    AV_BRAKE_START,
    AV_TURN_LEFT,
    AV_SCAN_READY,
    AV_STEP_BEGIN,
    AV_STEP_TURN,
    AV_STEP_SETTLE,
    AV_STEP_EXTRA,
    AV_FINAL_BRAKE,
    AV_TURN_BEST,
    AV_BRAKE_BEST,
    AV_ESCAPE
};

static int g_state = NAV_TRACKING;
static int g_cross_count = 0;       /* 已过的十字路口总数 */
static int g_inspect_done = 0;      /* 当前巡检点是否已投递 */
/* 停车等巡检完成的握手: do_inspection_work() 末尾置位, task_nav 跨轮轮询 */
static volatile uint8_t g_inspect_finished    = 0;
static uint32_t         g_wait_inspect_rounds = 0;

/* ---- 十字确认跨轮计数 ---- */
static int g_cross_hits = 0;          /* 连续判定为十字的轮数 */
static int g_cross_probe_rounds = 0;  /* 处于疑似十字状态的总轮数 (超时放弃用) */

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

/* ==================== 超声波 (有界轮询, 无无上限 while) ==================== */
/*
 * 最坏阻塞时间 = 触发脉冲 10us + 等 ECHO 变高 ≤ ULTRA_BOUNDED_WAIT_US
 *              + 等 ECHO 变低 ≤ ULTRA_BOUNDED_WAIT_US ≈ 12.01ms (< 15ms 节拍)
 * 正常情况: 等高 ~0.3ms + 回波宽度 (1m ≈ 5.83ms)。
 * 返回值: 毫米; 9999 = 超时/无回波。
 */
static int ultrasonic_read_mm(void)
{
    const uint32_t cycles_per_us = SystemCoreClock / 1000000U;
    const uint32_t budget_cycles = ULTRA_BOUNDED_WAIT_US * cycles_per_us;
    uint32_t start, end, timeout;

    dwt_init();

    HAL_GPIO_WritePin(ULTRA_TRIG_PORT, ULTRA_TRIG_PIN, GPIO_PIN_SET);
    delay_us(10);
    HAL_GPIO_WritePin(ULTRA_TRIG_PORT, ULTRA_TRIG_PIN, GPIO_PIN_RESET);

    /* ---- 等 ECHO 变高: 循环次数上限 + DWT 绝对时间上限 ---- */
    start = DWT->CYCCNT;
    timeout = 0;
    while (HAL_GPIO_ReadPin(ULTRA_ECHO_PORT, ULTRA_ECHO_PIN) == GPIO_PIN_RESET) {
        if (++timeout > ULTRA_WAIT_LOOP_MAX) return 9999;
        if ((DWT->CYCCNT - start) > budget_cycles) return 9999;
    }

    /* ---- 测高电平宽度: 同样双重上限, 超时即放弃 ---- */
    start = DWT->CYCCNT;
    timeout = 0;
    while (HAL_GPIO_ReadPin(ULTRA_ECHO_PORT, ULTRA_ECHO_PIN) == GPIO_PIN_SET) {
        if (++timeout > ULTRA_WAIT_LOOP_MAX) return 9999;
        if ((DWT->CYCCNT - start) > budget_cycles) return 9999;
    }
    end = DWT->CYCCNT;

    uint32_t us = (end - start) / cycles_per_us;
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

/* ==================== 跨轮定时工具 ==================== */
/* 距离 t0 是否已过 ms 毫秒 (tick 回绕安全, 不阻塞) */
static int elapsed_ms(TickType_t t0, uint32_t ms)
{
    return (int32_t)(xTaskGetTickCount() - t0) >= (int32_t)pdMS_TO_TICKS(ms);
}

/* ==================== 扫描式避障 (跨轮相位机) ==================== */
/*
 * 旋转车身，在 5 个方向测量距离，选空间最大的方向逃离。
 * 扫描范围: 左 90° → 右 90°，均匀分 NAV_SCAN_STEPS 步。
 * 方向编号: 0=最左, (STEPS-1)/2=正中, STEPS-1=最右
 * 每轮只推进一步, 用 elapsed_ms() 判断分段时长, 单轮不阻塞 (除有界测距)。
 */
static int        g_av_phase = AV_IDLE;
static TickType_t g_av_t0 = 0;
static int        g_av_i = 0;
static int        g_av_extra = 0;
static int        g_av_dist[NAV_SCAN_STEPS];
static int        g_av_max = 0;
static int        g_av_best = 0;
static uint32_t   g_av_wait_ms = 0;
static uint32_t   g_av_escape_rounds = 0;

/* 返回 1 表示本轮结束整段避障流程 (退出 NAV_AVOIDING) */
static int avoid_step(void)
{
    switch (g_av_phase) {

    case AV_BRAKE_START:               /* 0. 先刹停 100ms */
        motor_brake_all();
        g_av_t0 = xTaskGetTickCount();
        g_av_phase = AV_TURN_LEFT;
        return 0;

    case AV_TURN_LEFT:                 /* 1. 转向最左边 (左转 ~90°) */
        if (!elapsed_ms(g_av_t0, NAV_AVOID_BRAKE_MS)) return 0;
        LOG_I("=== Scanning obstacle avoidance ===");
        motor_set_speed(-NAV_SCAN_SPEED, NAV_SCAN_SPEED);
        g_av_t0 = xTaskGetTickCount();
        g_av_phase = AV_SCAN_READY;
        return 0;

    case AV_SCAN_READY:                /* 2. 等左侧就位后开始逐方向扫描 */
        if (!elapsed_ms(g_av_t0, NAV_SCAN_ANGLE_MS * (NAV_SCAN_STEPS / 2))) return 0;
        g_av_i = 0;
        g_av_max = 0;
        g_av_best = (NAV_SCAN_STEPS - 1) / 2;   /* 默认朝前 */
        g_av_phase = AV_STEP_BEGIN;
        return 0;

    case AV_STEP_BEGIN:                /* 3. 进入第 i 步: i>0 先右转一步, i==0 已就位 */
        if (g_av_i > 0) {
            motor_set_speed(NAV_SCAN_SPEED, -NAV_SCAN_SPEED);
            g_av_t0 = xTaskGetTickCount();
            g_av_phase = AV_STEP_TURN;
            return 0;
        }
        motor_brake_all();
        g_av_t0 = xTaskGetTickCount();
        g_av_phase = AV_STEP_SETTLE;
        return 0;

    case AV_STEP_TURN:                 /* 4. 转一步 (NAV_SCAN_ANGLE_MS) */
        if (!elapsed_ms(g_av_t0, NAV_SCAN_ANGLE_MS)) return 0;
        motor_brake_all();
        g_av_t0 = xTaskGetTickCount();
        g_av_phase = AV_STEP_SETTLE;
        return 0;

    case AV_STEP_SETTLE:               /* 5. 停稳 60ms 后测距 (测量本身有界 ≤12ms) */
        if (!elapsed_ms(g_av_t0, NAV_SCAN_SETTLE_MS)) return 0;
        g_av_dist[g_av_i] = ultrasonic_read_mm();
        g_av_extra = 0;
        g_av_t0 = xTaskGetTickCount();
        g_av_phase = AV_STEP_EXTRA;
        return 0;

    case AV_STEP_EXTRA:                /* 6. 间隔 40ms 补测 2 次, 取最大值抑制误差 */
        if (!elapsed_ms(g_av_t0, NAV_SCAN_EXTRA_MS)) return 0;
        {
            int d = ultrasonic_read_mm();
            if (d > g_av_dist[g_av_i]) g_av_dist[g_av_i] = d;
        }
        g_av_extra++;
        g_av_t0 = xTaskGetTickCount();
        if (g_av_extra < NAV_SCAN_EXTRA_TIMES) return 0;

        LOG_D("  scan[%d] = %d mm", g_av_i, g_av_dist[g_av_i]);
        if (g_av_dist[g_av_i] > g_av_max) {
            g_av_max  = g_av_dist[g_av_i];
            g_av_best = g_av_i;
        }
        g_av_i++;
        if (g_av_i < NAV_SCAN_STEPS) {
            g_av_phase = AV_STEP_BEGIN;
        } else {
            motor_brake_all();
            g_av_t0 = xTaskGetTickCount();
            g_av_phase = AV_FINAL_BRAKE;
        }
        return 0;

    case AV_FINAL_BRAKE:               /* 7. 扫描结束刹停 100ms, 转入最佳方向 */
        if (!elapsed_ms(g_av_t0, NAV_AVOID_BRAKE_MS)) return 0;
        LOG_I("Best direction: %d, distance: %d mm", g_av_best, g_av_max);
        {
            int center = (NAV_SCAN_STEPS - 1) / 2;
            int offset = g_av_best - center;  /* 负=偏左, 正=偏右, 0=正中 */

            if (offset < 0) {
                motor_set_speed(-NAV_SCAN_SPEED, NAV_SCAN_SPEED);       /* 左转 */
                g_av_wait_ms = (uint32_t)(NAV_SCAN_ANGLE_MS * (-offset));
            } else if (offset > 0) {
                motor_set_speed(NAV_SCAN_SPEED, -NAV_SCAN_SPEED);       /* 右转 */
                g_av_wait_ms = (uint32_t)(NAV_SCAN_ANGLE_MS * offset);
            } else {
                motor_brake_all();
                g_av_wait_ms = 0;
            }
        }
        g_av_t0 = xTaskGetTickCount();
        g_av_phase = AV_TURN_BEST;
        return 0;

    case AV_TURN_BEST:                 /* 8. 转到最佳方向 */
        if (g_av_wait_ms > 0 && !elapsed_ms(g_av_t0, g_av_wait_ms)) return 0;
        motor_brake_all();
        g_av_t0 = xTaskGetTickCount();
        g_av_phase = AV_BRAKE_BEST;
        return 0;

    case AV_BRAKE_BEST:                /* 9. 刹停 100ms 后朝开阔方向前进 */
        if (!elapsed_ms(g_av_t0, NAV_AVOID_BRAKE_MS)) return 0;
        LOG_I("Escape forward, searching for line...");
        motor_set_speed(NAV_ESCAPE_SPEED, NAV_ESCAPE_SPEED);
        g_av_escape_rounds = 0;
        g_av_phase = AV_ESCAPE;
        return 0;

    case AV_ESCAPE:                    /* 10. 每轮搜一次线, 最多 NAV_ESCAPE_MAX_ROUNDS 轮 */
        g_av_escape_rounds++;
        {
            uint8_t s = read_sensors();
            if (!is_lost(s) && !is_cross(s)) {
                motor_brake_all();
                LOG_I("Line found, resume tracking");
                g_av_phase = AV_IDLE;
                return 1;
            }
        }
        if (g_av_escape_rounds >= NAV_ESCAPE_MAX_ROUNDS) {
            motor_brake_all();
            LOG_W("Line NOT found after escape, will retry tracking");
            g_av_phase = AV_IDLE;
            return 1;
        }
        return 0;

    default:
        g_av_phase = AV_IDLE;
        return 1;
    }
}

/* ==================== 巡检作业投递 (nav 侧, 绝不阻塞) ==================== */
static void enqueue_inspection(int cross_num)
{
    inspect_job_t job;

    if (g_q_inspect == NULL) {
        LOG_W("g_q_inspect is NULL, inspection at cross #%d skipped", cross_num);
        return;
    }

    job.cross_num = (uint8_t)cross_num;
    if (xQueueSend(g_q_inspect, &job, 0) != pdPASS) {   /* 0 超时, 禁止阻塞 */
        LOG_W("Inspect queue full, cross #%d inspection dropped", cross_num);
        return;
    }
    LOG_I("Inspection job queued for cross #%d", cross_num);
}

/* ==================== 十字确认 (跨轮状态机) ==================== */
static void cross_reset(void)
{
    g_cross_hits = 0;
    g_cross_probe_rounds = 0;
}

/* 本轮采样一次十字结果: 累加到连续计数, 返回 1 表示确认十字 */
static int cross_sample(uint8_t s)
{
    g_cross_probe_rounds++;

    if (!is_cross(s)) {
        g_cross_hits = 0;        /* 断链 → 误判, 立即回退循迹 */
        return 0;
    }
    if (g_cross_hits < NAV_CROSS_DEBOUNCE) g_cross_hits++;
    return (g_cross_hits >= NAV_CROSS_DEBOUNCE);
}

/* 疑似十字观察太久仍未确认 → 放弃, 回到循迹 (上限可放弃) */
static int cross_expired(void)
{
    return (g_cross_probe_rounds >= NAV_CROSS_MAX_ROUNDS);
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

/* ==================== 非阻塞警示音 ==================== */
/* buzzer_warning() 会阻塞 100ms, nav 循环里改用"开→跨轮关"的方式 */
static int        g_buzz_pending = 0;
static TickType_t g_buzz_off_tick = 0;

static void buzzer_warning_nb(void)
{
    buzzer_on();
    g_buzz_off_tick = xTaskGetTickCount() + pdMS_TO_TICKS(100);
    g_buzz_pending = 1;
}

static void buzzer_warning_poll(void)
{
    if (g_buzz_pending && (int32_t)(xTaskGetTickCount() - g_buzz_off_tick) >= 0) {
        buzzer_off();
        g_buzz_pending = 0;
    }
}

/* ==================== 巡检执行体 (inspect 侧, 允许长时间阻塞) ==================== */
/*
 * 完整巡检: 舵机下压 → 500ms → 读土壤 → 抬起 → ESP32 拍照 → 存记录 → 蓝牙通知。
 * ESP32-CAM 单次拍照超时 10s, 因此只能放在 task_inspect 里跑。
 */
static void do_inspection_work(int cross_num)
{
    LOG_I(">>> INSPECTION at cross #%d <<<", cross_num);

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

    disease_record_save(cross_num, cls, cnf, label);
    bt_notify_disease(cross_num, cls, cnf, label);

    printf("\n");
    printf("  ===== Inspection Point #%d =====\n", cross_num);
    printf("  Soil:       %d%%\n", soil);
    printf("  Class:      %d (%s)\n", cls, label);
    printf("  Confidence: %d%%\n", cnf);
    printf("  =================================\n\n");

    LOG_I("Inspection done at cross #%d", cross_num);

    /* 通知 task_nav 可以起步 (跨轮轮询标志, 不阻塞) */
    g_inspect_finished = 1;
}

/* ==================== 主线程: 15ms 硬节拍 ==================== */
void task_nav(void *arg)
{
    uint8_t s, last_s = 0;
    TickType_t cross_pass_start = 0;
    uint32_t nav_tick = 0;      /* 15ms 轮次计数, 用于超声 60ms 分频和日志分频 */
    int dist = 9999;            /* 最近一次有效测距, 非测量轮次沿用 */
    (void)arg;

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
    g_inspect_finished    = 0;
    g_wait_inspect_rounds = 0;
    last_s           = 0;
    cross_pass_start = 0;
    g_av_phase       = AV_IDLE;
    cross_reset();
    buzzer_warning_poll();

    motor_brake_all();

    LOG_I("Auto-nav started (P control, M+R only)");
    LOG_I("Mode: %s line, inspect points: %d",
          NAV_LINE_BLACK ? "BLACK" : "WHITE", g_inspect_point_count);

    for (;;)
    {
        /* ==== 超声波: 每 4 轮(60ms) 触发一次测量; 其余轮次零等待, 沿用上次结果 ==== */
        if (g_state != NAV_AVOIDING && (nav_tick & 3) == 0) {
            dist = ultrasonic_read_mm();
        }
        nav_tick++;

        /* 非阻塞警示音到点关闭 */
        buzzer_warning_poll();

        /* ==== 避障判定 (所有非避障状态下都要检查) ==== */
        if (dist > 0 && dist < OBSTACLE_DISTANCE && g_state != NAV_AVOIDING) {
            LOG_I("Obstacle at %d mm (< %d), enter avoid mode", dist, OBSTACLE_DISTANCE);
            motor_brake_all();
            if (dist < 150) {
                g_buzz_pending = 0;
                buzzer_alarm_start();
            } else {
                buzzer_warning_nb();
            }
            g_av_phase = AV_BRAKE_START;
            g_state = NAV_AVOIDING;
        }

        /* ==== 状态机 ==== */
        switch (g_state) {

        /* ---- 正常循迹 ---- */
        case NAV_TRACKING:
            s = read_sensors();

            /* 十字检测: 本轮只采样一次, 结果累加到静态计数, 跨轮判断 (单轮不等待) */
            if (is_cross(s)) {
                motor_brake_all();      /* 疑似十字 → 本轮先刹停 */
                if (cross_sample(s)) {
                    g_cross_count++;
                    g_inspect_done = 0;
                    cross_reset();
                    g_state = NAV_CROSS_DETECT;
                    LOG_I("Cross #%d confirmed", g_cross_count);
                    break;
                }
                if (cross_expired()) {
                    LOG_D("Cross not confirmed in %d rounds, give up, resume tracking",
                          NAV_CROSS_MAX_ROUNDS);
                    cross_reset();
                }
                break;                  /* 未确认: 本轮不再驱动电机, 下一轮继续采样 */
            }

            /* 非十字: 误判回退循迹 (可回退) */
            if (g_cross_probe_rounds > 0) {
                LOG_D("False cross, rollback to tracking");
                cross_reset();
            }

            /* 日志分频: 每 8 轮(120ms) 打印一次, 且刻意避开测量轮次, 不占用 15ms 预算 */
            if ((nav_tick & 7) == 2) {
                LOG_D("TRACK: L=%d M=%d R=%d  dist=%d  cross_count=%d",
                      !!(s & TRACK_LEFT), !!(s & TRACK_MIDDLE), !!(s & TRACK_RIGHT),
                      dist, g_cross_count);
            }

            do_tracking(s, &last_s);
            break;

        /* ---- 刚确认十字 ---- */
        case NAV_CROSS_DETECT:
            /* 巡检点: 刹停 → 投递作业(0 超时) → 转入"等完成"状态。
             * 刹停是因为舵机探头要在静止状态压入土壤, 行驶中采样会拖坏读数。 */
            if (is_inspect_point() && !g_inspect_done) {
                motor_brake_all();
                g_inspect_finished    = 0;   /* 先清标志, 防止上一轮的残留被误读 */
                g_wait_inspect_rounds = 0;
                enqueue_inspection(g_cross_count);
                g_inspect_done = 1;
                g_state        = NAV_WAIT_INSPECT;
                LOG_I("Cross #%d: braked, waiting inspection", g_cross_count);
                break;
            }

            /* 不是巡检点(或本路口已巡检过)，直行通过十字 */
            motor_set_speed(TRACK_SPEED_FAST, TRACK_SPEED_FAST);
            cross_pass_start = xTaskGetTickCount();
            g_state = NAV_CROSS_PASSING;
            LOG_D("Cross #%d: passing through", g_cross_count);
            break;

        /* ---- 巡检点停车中: 每轮只读一次标志, 耗时约 0 ---- */
        case NAV_WAIT_INSPECT:
            motor_brake_all();               /* 保持刹停, 防止溜车 */
            if (g_inspect_finished || ++g_wait_inspect_rounds >= NAV_INSPECT_WAIT_MAX_ROUNDS) {
                if (!g_inspect_finished)
                    LOG_W("Inspect wait timeout (%u rounds), cross #%d resume",
                          (unsigned)g_wait_inspect_rounds, g_cross_count);
                else
                    LOG_I("Inspection finished, cross #%d resume", g_cross_count);
                g_inspect_finished = 0;
                motor_set_speed(TRACK_SPEED_FAST, TRACK_SPEED_FAST);
                cross_pass_start = xTaskGetTickCount();
                g_state = NAV_CROSS_PASSING;
            }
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
                cross_reset();
                LOG_D("Cross #%d: passed, back to tracking", g_cross_count);
            }
            break;

        /* ---- 扫描避障 (每轮推进一步) ---- */
        case NAV_AVOIDING:
            if (avoid_step()) {
                buzzer_alarm_stop();
                buzzer_off();
                g_buzz_pending = 0;
                g_state = NAV_TRACKING;
                last_s = 0;
                dist = 9999;            /* 丢弃避障前的旧距离, 防止立刻重复触发 */
                cross_reset();
                LOG_I("Avoid done, back to tracking");
            }
            break;

        } /* end switch */

        vTaskDelay(pdMS_TO_TICKS(TRACK_LOOP_DELAY_MS));   /* 15ms 硬节拍 */
    }
}

/* ==================== 巡检线程: 队列驱动 ==================== */
void task_inspect(void *arg)
{
    inspect_job_t job;

    (void)arg;

    disease_inspect_init();     /* 本任务只需保证 ESP32-CAM 就绪 */

    /* 防御: 队列没创建时空转, 避免空指针解引用 */
    if (g_q_inspect == NULL) {
        LOG_E("g_q_inspect is NULL, inspect task idle");
        for (;;) {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }

    LOG_I("Inspect task started, waiting for jobs");

    for (;;) {
        if (xQueueReceive(g_q_inspect, &job, portMAX_DELAY) == pdPASS) {
            do_inspection_work((int)job.cross_num);
        }
    }
}

/* ==================== 兼容旧入口名 ==================== */
void auto_nav_thread_entry(void *parameter)
{
    task_nav(parameter);
}

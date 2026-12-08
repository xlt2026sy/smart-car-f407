#include "irrigation.h"
#define DBG_TAG "irrigation"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "soil_moisture.h"
#include "rain_sensor.h"
/* 传感器模块不在本练习内, 只声明用到的两个接口
 * (真实工程: app/soil_moisture.h / app/rain_sensor.h) */
int soil_moisture_read(void);   /* 0~100, 失败 -1 */
int rain_is_detected(void);     /* 1 = 有雨, 0 = 无雨 */

/* ==================== 状态机 (已写好) ==================== */
enum irri_state {
    STATE_IDLE = 0,     /* 待机: 检测湿度 + 雨滴 */
    STATE_PUMPING,      /* 浇水: 泵运行中 */
    STATE_COOLDOWN,     /* 冷却: 等土壤吸饱水再测 */
};

/* 连续 N 次检测到下雨才确认 (防误判) */
#define RAIN_VOTE_NEED  3

static enum irri_state g_state = STATE_IDLE;
static TickType_t g_state_enter = 0;     /* 进入当前状态的时刻 */
static int g_pump_running = 0;
static int g_thread_running = 0;
static int g_daily_count = 0;            /* 今天浇了几次 */
static TickType_t g_last_reset_tick = 0;
static int g_rain_cached = 0;            /* 已确认下雨 */
static int g_rain_vote = 0;              /* 连续下雨票数 */

/* ==================== 泵控制 (已写好) ==================== */
static void pump_pin_write(int level)
{
    HAL_GPIO_WritePin(PUMP_PORT, PUMP_PIN, level ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

int irrigation_init(void)
{
    __HAL_RCC_GPIOE_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin   = PUMP_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(PUMP_PORT, &gpio);

#if RELAY_ACTIVE_LOW
    pump_pin_write(1);   /* 低电平触发: 初始关 = 输出高 */
#else
    pump_pin_write(0);   /* 高电平触发: 初始关 = 输出低 */
#endif

    soil_moisture_init();
    LOG_I("Irrigation init OK, relay=PE2, soil=PA0");
    return OK;
}

void irrigation_pump_on(void)
{
#if RELAY_ACTIVE_LOW
    pump_pin_write(0);
#else
    pump_pin_write(1);
#endif
    g_pump_running = 1;
}

void irrigation_pump_off(void)
{
#if RELAY_ACTIVE_LOW
    pump_pin_write(1);
#else
    pump_pin_write(0);
#endif
    g_pump_running = 0;
}

int irrigation_pump_is_running(void)
{
    return g_pump_running;
}

/* ==================== 你写: 任务 + 三态机 ==================== */
static void irrigation_thread_entry(void *parameter)
{
    int moisture;
    (void)parameter;

    irrigation_init();

    /* TODO 1: 初始化状态
     *   g_rain_vote       = rain_is_detected() ? 1 : 0;   // 启动先投一票
     *   g_rain_cached     = 0;
     *   g_state           = STATE_IDLE;
     *   g_state_enter     = xTaskGetTickCount();
     *   g_daily_count     = 0;
     *   g_last_reset_tick = xTaskGetTickCount();
     */
    g_rain_vote =rain_is_detected() ? 1 : 0;
    g_rain_cached = 0;
    g_state = STATE_IDLE;
    g_state_enter = xTaskGetTickCount();
    g_daily_count = 0;
    g_last_reset_tick = xTaskGetTickCount();

    while (g_thread_running) {
        /* TODO 2: moisture = soil_moisture_read(); */
    moisture = soil_moisture_read();
        /* TODO 3: 每 24 小时把 "今日浇水次数" 清零
         *   if ((xTaskGetTickCount() - g_last_reset_tick) >=
         *       pdMS_TO_TICKS(24 * 60 * 60 * 1000)) {
         *       g_daily_count = 0;
         *       g_last_reset_tick = xTaskGetTickCount();
         *   }
         */
        if ((xTaskGetTickCount() - g_last_reset_tick) >= pdMS_TO_TICKS(24 * 60 * 60 * 1000)) {
            g_daily_count = 0;
            g_last_reset_tick = xTaskGetTickCount();
        }
        /* TODO 4: switch (g_state) 三态机
         *
         *   case STATE_IDLE:
         *     // a) 雨滴投票: 连续 3 次才确认
         *     if (rain_is_detected()) {
         *         g_rain_vote++;
         *         if (g_rain_vote >= RAIN_VOTE_NEED) g_rain_cached = 1;
         *     } else {
         *         g_rain_vote = 0;
         *         g_rain_cached = 0;
         *     }
         *     // b) 下雨就不浇
         *     if (g_rain_cached) break;
         *     // c) 土干 + 没超每日上限 -> 开泵
         *     if (moisture >= 0 && moisture < IRRIGATION_THRESHOLD) {
         *         if (g_daily_count >= IRRIGATION_DAILY_LIMIT) break;
         *         irrigation_pump_on();
         *         g_daily_count++;
         *         g_state = STATE_PUMPING;
         *         g_state_enter = xTaskGetTickCount();
         *     }
         *     break;
         *
         *   case STATE_PUMPING:
         *     // 泵开够 PUMP_TIME -> 关泵, 进冷却
         *     if ((xTaskGetTickCount() - g_state_enter) >=
         *         pdMS_TO_TICKS(IRRIGATION_PUMP_TIME)) {
         *         irrigation_pump_off();
         *         g_state = STATE_COOLDOWN;
         *         g_state_enter = xTaskGetTickCount();
         *     }
         *     break;
         *
         *   case STATE_COOLDOWN:
         *     // 冷却够 COOLDOWN -> 回到 IDLE
         *     if ((xTaskGetTickCount() - g_state_enter) >=
         *         pdMS_TO_TICKS(IRRIGATION_COOLDOWN)) {
         *         g_state = STATE_IDLE;
         *     }
         *     break;
         */
    case STATE_IDLE:
        if (rain_is_detected()){
            g_rain_vote++;
            if (g_rain_vote >= RAIN_VOTE_NEED) g_rain_cached = 1;
        } else {
            g_rain_vote = 0;
            g_rain_cached = 0;
        }
        if (g_rain_cached) break;
        if (moisture >= 0 && moisture < IRRIGATION_THRESHOLD) {
            if (g_daily_count >= IRRIGATION_DAILY_LIMIT) break;
            irrigation_pump_on();
            g_daily_count++;
            g_state = STATE_PUMPING;
            g_state_enter = xTaskGetTickCount();
        }
        break;
    case STATE_PUMPING:
        if ((xTaskGetTickCount() - g_state_enter) >= pdMS_TO_TICKS(IRRIGATION_PUMP_TIME)) {
            irrigation_pump_off();
            g_state = STATE_COOLDOWN;
            g_state_enter = xTaskGetTickCount();
        }
        break;
    case STATE_COOLDOWN:
        if ((xTaskGetTickCount() - g_state_enter) >= pdMS_TO_TICKS(IRRIGATION_COOLDOWN)) {
            g_state = STATE_IDLE;
        }
        break;
    }

    irrigation_pump_off();   /* 退出时兜底关泵 */
}

/* ==================== 启动/停止 (已写好) ==================== */
void irrigation_start(void)
{
    if (g_thread_running) return;

    g_thread_running = 1;
    if (xTaskCreate(irrigation_thread_entry, "irrigation", 512, NULL, 1, NULL) != pdPASS) {
        g_thread_running = 0;
        LOG_E("Failed to create irrigation thread");
        return;
    }
    LOG_I("Auto irrigation started");
}

void irrigation_stop(void)
{
    g_thread_running = 0;
    irrigation_pump_off();
    g_state = STATE_IDLE;
    LOG_I("Auto irrigation stopped");
}

#include "irrigation.h"
#define DBG_TAG "irrigation"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "soil_moisture.h"
#include "rain_sensor.h"

enum irri_state {
    STATE_IDLE = 0,
    STATE_PUMPING,
    STATE_COOLDOWN,
};

#define RAIN_VOTE_NEED          3               /* 连续 3 次下雨才确认 */

static enum irri_state g_state = STATE_IDLE;
static TickType_t g_state_enter = 0;
static int g_pump_running = 0;
static int g_thread_running = 0;
static int g_daily_count = 0;
static TickType_t g_last_reset_tick = 0;
static int g_rain_cached = 0;
static int g_rain_vote = 0;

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
    pump_pin_write(1);   /* 低电平触发: 初始关 (HIGH) */
#else
    pump_pin_write(0);   /* 高电平触发: 初始关 (LOW) */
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

static void irrigation_thread_entry(void *parameter)
{
    int moisture;
    (void)parameter;

    irrigation_init();

    /* 启动时投第一票，后续每轮累计，连续 3 票才确认下雨 */
    g_rain_vote = rain_is_detected() ? 1 : 0;
    g_rain_cached = 0;

    g_state = STATE_IDLE;
    g_state_enter = xTaskGetTickCount();
    g_daily_count = 0;
    g_last_reset_tick = xTaskGetTickCount();

    while (g_thread_running) {
        moisture = soil_moisture_read();

        if ((xTaskGetTickCount() - g_last_reset_tick) >=
            pdMS_TO_TICKS(24 * 60 * 60 * 1000)) {
            g_daily_count = 0;
            g_last_reset_tick = xTaskGetTickCount();
            LOG_I("Daily irrigation count reset");
        }

        switch (g_state) {

        case STATE_IDLE: {
            int threshold = IRRIGATION_THRESHOLD;
            LOG_I("irrigation: moisture=%d%% threshold=%d%%", moisture, threshold);

            /* 每轮投票：连续 N 次下雨才确认 (防误判) */
            if (rain_is_detected()) {
                g_rain_vote++;
                if (g_rain_vote >= RAIN_VOTE_NEED) {
                    g_rain_cached = 1;
                }
                LOG_I("Rain vote %d/%d", g_rain_vote, RAIN_VOTE_NEED);
            } else {
                g_rain_vote = 0;
                g_rain_cached = 0;
            }

            if (g_rain_cached) {
                break;
            }

            if (moisture >= 0 && moisture < threshold) {
                if (g_daily_count >= IRRIGATION_DAILY_LIMIT) {
                    LOG_W("Daily limit reached (%d/%d), skip irrigation", g_daily_count, IRRIGATION_DAILY_LIMIT);
                    break;
                }
                LOG_I("Soil dry (%d%%), starting pump (%d/%d today)", moisture, g_daily_count + 1, IRRIGATION_DAILY_LIMIT);
                irrigation_pump_on();
                g_daily_count++;
                g_state = STATE_PUMPING;
                g_state_enter = xTaskGetTickCount();
            }
            }
            break;

        case STATE_PUMPING:
            if ((xTaskGetTickCount() - g_state_enter) >=
                pdMS_TO_TICKS(IRRIGATION_PUMP_TIME)) {
                irrigation_pump_off();
                LOG_I("Pump off, cooldown %dms", IRRIGATION_COOLDOWN);
                g_state = STATE_COOLDOWN;
                g_state_enter = xTaskGetTickCount();
            }
            break;

        case STATE_COOLDOWN:
            if ((xTaskGetTickCount() - g_state_enter) >=
                pdMS_TO_TICKS(IRRIGATION_COOLDOWN)) {
                g_state = STATE_IDLE;
            }
            break;
        }

        vTaskDelay(pdMS_TO_TICKS(IRRIGATION_CHECK_INTERVAL));
    }

    irrigation_pump_off();
}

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

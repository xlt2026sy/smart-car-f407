#include "buzzer.h"
#define DBG_TAG "buzzer"
#include "board.h"

static int buzzer_inited = 0;   /* 防呆标志 */

int buzzer_init(void)
{
    /* TODO 1: 打开 GPIOA 时钟 (__HAL_RCC_GPIOA_CLK_ENABLE) */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = BUZZER_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed =GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(BUZZER_PORT, &gpio);
    /* TODO 2: 用 GPIO_InitTypeDef 把 BUZZER_PIN 配成:
     *         推挽输出 (GPIO_MODE_OUTPUT_PP)、无上下拉、低速
     *         然后 HAL_GPIO_Init(BUZZER_PORT, &gpio)
     */
    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_SET);
    /* TODO 3: 上电默认关。PNP 低电平有效 → "关" 该写哪个电平?
     *         用 HAL_GPIO_WritePin() 写一次
     */
    buzzer_inited = 1;
    /* TODO 4: 置 buzzer_inited = 1 */
    /* TODO 5: LOG_I("Buzzer init success on PA5"); */
     LOG_I("Buzzer init success on PA5");
    return OK;
}

void buzzer_on(void)
{
    /* TODO: 先判断 buzzer_inited;
     *       再写 GPIO 让蜂鸣器响 (想想低电平有效该写 SET 还是 RESET)
     */
    if (!buzzer_inited)return;
        HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_RESET);
}

void buzzer_off(void)
{
    /* TODO: 先判断 buzzer_inited; 再写 GPIO 让蜂鸣器停 */
    if (!buzzer_inited)return;
        HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_SET);
}

/* ==================== Step 1.5: 业务语义层 ==================== */
/* TODO(先做这个): vTaskDelay / pdMS_TO_TICKS 从哪来?
 *   在文件顶部想想还需要 #include 哪两个头文件 */

/* 阻塞式响 times 次: 响 on_ms -> 停 off_ms */
void buzzer_beep(int times, int on_ms, int off_ms)
{
    /* TODO 1: for 循环 times 次
     * TODO 2: 每轮 = 响(on) -> vTaskDelay(on_ms) -> 停(off) -> vTaskDelay(off_ms)
     * TODO 3: 最后一拍响完还要不要再等 off_ms? 自己判断, 给个理由
     * TODO 4: 复用 buzzer_on()/buzzer_off(), 不要重写 GPIO
     */
}

/* 短鸣预警: 响一下自动停 */
void buzzer_warning(void)
{
    /* TODO: 响 -> vTaskDelay(一个较短时间) -> 停 */
}

/* 长鸣报警开始: 只开不停, 由业务决定何时停 */
void buzzer_alarm_start(void)
{
    /* TODO: 复用 buzzer_on() */
}

/* 长鸣报警结束 */
void buzzer_alarm_stop(void)
{
    /* TODO: 复用 buzzer_off() */
}

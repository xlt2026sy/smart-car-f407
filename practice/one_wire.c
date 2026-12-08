#include "one_wire.h"
#define DBG_TAG "one_wire"
#include "board.h"   /* delay_us() / HAL_RCC 宏 */

/* ==================== 寄存器级底层 (已写好) ==================== */
/* 全部用 __builtin_ctz(pin) 把 GPIO_PIN_x 掩码转成引脚号:
 * GPIO_PIN_9 = 0x0200 -> 9, 这样一套代码适配任意引脚 */

static inline void ow_mode_out(one_wire_t bus)
{
    uint32_t n = __builtin_ctz(bus.pin);
    bus.port->MODER = (bus.port->MODER & ~(3UL << (n * 2))) | (1UL << (n * 2));
}

static inline void ow_mode_in(one_wire_t bus)
{
    uint32_t n = __builtin_ctz(bus.pin);
    bus.port->MODER &= ~(3UL << (n * 2));
}

static inline void ow_low(one_wire_t bus)
{
    uint32_t n = __builtin_ctz(bus.pin);
    bus.port->BSRR = (1UL << (n + 16));    /* BSRR 高 16 位 = 复位该脚 */
}

static inline void ow_high(one_wire_t bus)
{
    uint32_t n = __builtin_ctz(bus.pin);
    bus.port->BSRR = (1UL << n);           /* BSRR 低 16 位 = 置位该脚 */
}

static inline int ow_in(one_wire_t bus)
{
    uint32_t n = __builtin_ctz(bus.pin);
    return (bus.port->IDR >> n) & 1;
}

static int ow_inited = 0;

static void ow_gpio_init(one_wire_t bus)
{
    if (ow_inited) return;

    if      (bus.port == GPIOA) __HAL_RCC_GPIOA_CLK_ENABLE();
    else if (bus.port == GPIOB) __HAL_RCC_GPIOB_CLK_ENABLE();
    else if (bus.port == GPIOC) __HAL_RCC_GPIOC_CLK_ENABLE();
    else if (bus.port == GPIOD) __HAL_RCC_GPIOD_CLK_ENABLE();
    else if (bus.port == GPIOE) __HAL_RCC_GPIOE_CLK_ENABLE();
    else if (bus.port == GPIOF) __HAL_RCC_GPIOF_CLK_ENABLE();

    ow_inited = 1;
}

/* ==================== 范例 (已写好, 给你对照) ==================== */
/* 复位脉冲: 主机拉低 480us -> 释放 -> 等 70us, 之后交给 bus_ack 收应答 */
void bus_rst(one_wire_t bus)
{
    ow_gpio_init(bus);
    ow_mode_out(bus);
    ow_low(bus);
    delay_us(480);
    ow_mode_in(bus);      /* 释放: 切成输入 */
    delay_us(70);
}

/* ==================== 下面这三个你自己写 ==================== */
uint8_t bus_ack(one_wire_t bus)
{
    /* 从机在复位后 15~60us 内会把线拉低(存在脉冲), 我们要抓这个"先低后高"
     * TODO 1: 阶段一: 等线变低 —— while (ow_in(bus)) 循环, 带 retry 上限 200
     *           超了还是高 -> return 0   (不在, 超时保从机护!)
     * TODO 2: 阶段二: 等线变高 —— while (!ow_in(bus)) 循环, 带 retry 上限 240
     *           超了 -> return 0
     * TODO 3: 两步都过 -> return 1
     * 每次循环里要 delay_us(1)
     */
    uint16_t retry = 0;

    while (ow_in(bus)){
        if (retry++ > 200){
            return 0;
        }
        delay_us(1);
    }
     retry = 0;

    while (!ow_in(bus))
    {
        if (retry++ > 240){
            return 0;
        }
        delay_us(1);
    }

    return 1;
}

void bus_write_byte(one_wire_t bus, uint8_t byte)
{
    /* 逐位写, LSB 先出。每个 bit 时隙总长 ~60us, 波形:
     *   ow_mode_out -> ow_low -> delay_us(2)
     *   -> 若该位 == 1: 立刻 ow_high  (提前释放 = 写 1)
     *   -> delay_us(58)              (凑满 60)
     *   -> ow_high                   (保险: 位==0 时到这才释放)
     *   -> delay_us(2)               (时隙间恢复)
     * 循环 8 次, 每轮 byte >>= 1; 结束后 ow_mode_in
     */
    ow_mode_out(bus);
    for (uint8_t i = 0; i < 8; i++){
        ow_low(bus);
        delay_us(2);
        if (byte & 0x01){
            ow_high(bus);
        }
        delay_us(58);
        ow_high(bus);
        delay_us(2);
        byte >>= 1;
    }
    ow_mode_in(bus);
}

uint8_t bus_read_byte(one_wire_t bus)
{
    /* 逐位读, LSB 先出。每个 bit 时隙:
     *   ow_mode_out -> ow_low -> delay_us(2)   (主机拉低, 启动读时隙)
     *   -> ow_mode_in -> delay_us(10)          (放手, 让从机控制线)
     *   -> 采样 ow_in(bus): 为 1 就把结果高位记 1
     *   -> delay_us(50)                        (补齐到 ~60)
     * 提示: 因为最后要取出 8 bit, 常见写法是每轮先 "data >>= 1",
     *       采样到 1 时置 "data |= 0x80" —— 这样 8 轮后正好排好序
     */
    uint8_t data = 0;
    for(uint8_t i =0; i< 8; i++ ){
        ow_mode_out(bus);
        ow_low(bus);
        delay_us(2);
        ow_mode_in(bus);
        delay_us(10);
        data >>= 1;
        if (ow_in(bus)){
            data |=0x80;
        }
        delay_us(50);
    }
    return data;
}

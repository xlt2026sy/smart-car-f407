#include "one_wire.h"
#define DBG_TAG "one_wire"
#include "board.h"

/* 直接操作寄存器，保证单总线微秒级时序 */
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
    bus.port->BSRR = (1UL << (n + 16));
}

static inline void ow_high(one_wire_t bus)
{
    uint32_t n = __builtin_ctz(bus.pin);
    bus.port->BSRR = (1UL << n);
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

void bus_rst(one_wire_t bus)
{
    ow_gpio_init(bus);
    ow_mode_out(bus);
    ow_low(bus);
    delay_us(480);
    ow_mode_in(bus);
    delay_us(70);
}

uint8_t bus_ack(one_wire_t bus)
{
    uint8_t retry = 0;
    while (ow_in(bus) && retry < 200) { retry++; delay_us(1); }
    if (retry >= 200) return 0;

    retry = 0;
    while (!ow_in(bus) && retry < 240) { retry++; delay_us(1); }
    if (retry >= 240) return 0;

    return 1;
}

void bus_write_byte(one_wire_t bus, uint8_t byte)
{
    ow_mode_out(bus);
    for (int i = 0; i < 8; i++) {
        ow_low(bus);
        delay_us(2);
        if (byte & 0x01) ow_high(bus);
        delay_us(58);
        ow_high(bus);
        delay_us(2);
        byte >>= 1;
    }
    ow_mode_in(bus);
}

uint8_t bus_read_byte(one_wire_t bus)
{
    uint8_t data = 0;
    for (int i = 0; i < 8; i++) {
        data >>= 1;
        ow_mode_out(bus);
        ow_low(bus);
        delay_us(2);
        ow_mode_in(bus);
        delay_us(10);
        if (ow_in(bus)) data |= 0x80;
        delay_us(50);
    }
    return data;
}

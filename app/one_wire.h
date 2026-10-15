#ifndef __ONE_WIRE_H
#define __ONE_WIRE_H

#include <stdint.h>
#include "stm32f4xx_hal.h"
#include "board.h"

/* 单总线实例：GPIO 端口 + 引脚掩码 */
typedef struct {
    GPIO_TypeDef *port;
    uint16_t      pin;   /* GPIO_PIN_x 掩码 */
} one_wire_t;

/* DS18B20 总线实例（PB9） */
#define DS18B20_OW  ((one_wire_t){DS18B20_PORT, DS18B20_PIN})

void    bus_rst(one_wire_t bus);
uint8_t bus_ack(one_wire_t bus);
void    bus_write_byte(one_wire_t bus, uint8_t byte);
uint8_t bus_read_byte(one_wire_t bus);

#endif /* __ONE_WIRE_H */

#ifndef __ONE_WIRE_H
#define __ONE_WIRE_H

#include <stdint.h>
#include "stm32f4xx_hal.h"   /* GPIO_TypeDef */

/* 注意: 本头文件不 include board.h —— 否则会把 DBG_TAG 的默认定义
 * 提前拉进来, 导致 .c 里 #define DBG_TAG "one_wire" 变成重复定义 */

/* 单总线实例: GPIO 端口 + 引脚掩码 */
typedef struct {
    GPIO_TypeDef *port;
    uint16_t      pin;   /* GPIO_PIN_x 掩码 */
} one_wire_t;

/* 本项目 DS18B20 挂在 PB9
 * (正式工程从 board.h 的 DS18B20_PORT / DS18B20_PIN 取, 这里写死便于练习) */
#define DS18B20_OW  ((one_wire_t){ GPIOB, GPIO_PIN_9 })

void    bus_rst(one_wire_t bus);
uint8_t bus_ack(one_wire_t bus);
void    bus_write_byte(one_wire_t bus, uint8_t byte);
uint8_t bus_read_byte(one_wire_t bus);

#endif /* __ONE_WIRE_H */

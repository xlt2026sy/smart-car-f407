#ifndef __I2C_H
#define __I2C_H

#include "stm32f4xx_hal.h"
#include <stdint.h>

int i2c1_init(void);

/* 原始写 2 字节（OLED SSD1306: 控制字节 + 数据） */
int I2C_write(uint8_t addr, uint8_t ctrl, uint8_t data);

/* 寄存器读/写（DS3231 等 I2C 设备） */
int I2C_read_regs(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t len);
int I2C_write_regs(uint8_t addr, uint8_t reg, const uint8_t *buf, uint8_t len);

#endif /* __I2C_H */

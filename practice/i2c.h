#ifndef __I2C_H
#define __I2C_H

#include <stdint.h>

/* 注意: 本头文件不 include board.h —— 否则会把 DBG_TAG 的默认定义
 * 提前拉进来, 导致 .c 里 #define DBG_TAG "i2c" 变成重复定义 */

int i2c1_init(void);

/* 裸传输: 无"寄存器"概念, 直接发 2 字节 (ctrl, data) */
int I2C_write(uint8_t addr, uint8_t ctrl, uint8_t data);

/* 带寄存器地址的读写 */
int I2C_write_regs(uint8_t addr, uint8_t reg, const uint8_t *buf, uint8_t len);
int I2C_read_regs (uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t len);

#endif /* __I2C_H */

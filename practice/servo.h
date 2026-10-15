#ifndef __SERVO_H
#define __SERVO_H

/* 注意: 本头文件不 include board.h —— 否则会把 DBG_TAG 的默认定义
 * 提前拉进来, 导致 .c 里 #define DBG_TAG "servo" 变成重复定义 */

void servo_init(void);

/* angle: 0~180 度, 内部会限幅 */
void servo_set_angle(int angle);

#endif /* __SERVO_H */

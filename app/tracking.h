#ifndef __TRACKING_H
#define __TRACKING_H

#include <stdint.h>

/* 传感器原始状态位掩码（硬件原始值: 白线=0, 黑地=1）
 * auto_nav.c read_sensors() 通过 XOR 0x07 取反 */
#define TRACK_LEFT    0x01
#define TRACK_MIDDLE  0x02
#define TRACK_RIGHT   0x04

/* 循迹速度参数 (%) */
#define TRACK_SPEED_FAST     55
#define TRACK_SPEED_NORMAL   40
#define TRACK_SPEED_TURN     35
#define TRACK_SPEED_SLOW     30
#define TRACK_SPEED_SEARCH   25
#define TRACK_LOOP_DELAY_MS  15

int     tracking_init(void);
uint8_t tracking_read(void);
int     tracking_line_detected(void);

#endif /* __TRACKING_H */

#ifndef __BUZZER_H
#define __BUZZER_H

/* 注意: 本头文件不 include board.h —— 否则会把 DBG_TAG 的默认定义
 * 提前拉进来, 导致 .c 里 #define DBG_TAG "buzzer" 变成重复定义 */

int  buzzer_init(void);
void buzzer_on(void);
void buzzer_off(void);

/* 阻塞式响 N 次: 响 on_ms -> 停 off_ms, 重复 times 次 */
void buzzer_beep(int times, int on_ms, int off_ms);

/* 分级报警: 短鸣预警 / 长鸣报警(手动停) */
void buzzer_warning(void);
void buzzer_alarm_start(void);
void buzzer_alarm_stop(void);

#endif /* __BUZZER_H */

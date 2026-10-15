#ifndef __BUZZER_H
#define __BUZZER_H

int  buzzer_init(void);
void buzzer_on(void);
void buzzer_off(void);

/* 阻塞式响 N 次 */
void buzzer_beep(int times, int on_ms, int off_ms);

/* 分级报警：短鸣预警 / 长鸣报警 */
void buzzer_warning(void);
void buzzer_alarm_start(void);
void buzzer_alarm_stop(void);

#endif /* __BUZZER_H */

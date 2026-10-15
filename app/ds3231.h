#ifndef __DS3231_H
#define __DS3231_H

#include <stdint.h>

#define DS3231_ADDR  0x68

typedef struct {
    int year;    /* 2000-2099 */
    int month;   /* 1-12 */
    int day;     /* 1-31 */
    int hour;    /* 0-23 */
    int min;     /* 0-59 */
    int sec;     /* 0-59 */
} ds3231_time_t;

int   ds3231_init(void);
int   ds3231_read_time(ds3231_time_t *t);
int   ds3231_set_time(const ds3231_time_t *t);
float ds3231_read_temp(void);

#endif /* __DS3231_H */

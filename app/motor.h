#ifndef __MOTOR_H
#define __MOTOR_H

#include "stm32f4xx_hal.h"

/* 电机 ID */
enum motor_id {
    MOTOR_ID_LEFT = 0,
    MOTOR_ID_RIGHT,
    MOTOR_ID_NUM
};

int  motor_init(void);
int  motor_speed(enum motor_id id, int speed);   /* speed: -100 ~ 100 */
void motor_set_speed(int left_speed, int right_speed);
void motor_brake(enum motor_id id);
void motor_brake_all(void);

#endif /* __MOTOR_H */

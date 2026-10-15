#ifndef __MOTOR_H
#define __MOTOR_H

/* 最小版本: 只驱动左轮
 * speed: -100..100, 正=正转, 负=反转, 0=刹车 */
int  motor_init(void);
void motor_set_speed(int speed);

#endif /* __MOTOR_H */

#ifndef __IRRIGATION_H
#define __IRRIGATION_H

/* 继电器有效电平: 0=低电平触发, 1=高电平触发 (PE2 高触发) */
#define RELAY_ACTIVE_LOW        0

/* 滴灌参数 */
#define IRRIGATION_THRESHOLD      30    /* 土壤湿度 < 30% 自动浇水 */
#define IRRIGATION_PUMP_TIME      3000  /* 水泵运行 3 秒 */
#define IRRIGATION_COOLDOWN       10000 /* 两次浇水最小间隔 10 秒 */
#define IRRIGATION_CHECK_INTERVAL 1000  /* 状态机一轮周期 1 秒, 由 housekeeping 任务驱动 irrigation_step() */
#define IRRIGATION_DAILY_LIMIT    5     /* 每日最大浇水次数 */

int  irrigation_init(void);         /* 只做初始化, 不创建任务 */
void irrigation_step(void);         /* 执行一轮状态机, 内部不阻塞 */
void irrigation_stop(void);
void irrigation_pump_on(void);
void irrigation_pump_off(void);
int  irrigation_pump_is_running(void);

#endif /* __IRRIGATION_H */

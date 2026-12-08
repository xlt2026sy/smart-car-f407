#ifndef __IRRIGATION_H
#define __IRRIGATION_H

/* 注意: 本头文件不 include board.h —— 避免 DBG_TAG 重复定义 */

/* 继电器有效电平: 0 = 低电平触发, 1 = 高电平触发 (本项目 PE2 高触发) */
#define RELAY_ACTIVE_LOW        0

/* 滴灌参数 */
#define IRRIGATION_THRESHOLD      30    /* 土壤湿度 < 30% 自动浇水 */
#define IRRIGATION_PUMP_TIME      3000  /* 水泵运行 3 秒 */
#define IRRIGATION_COOLDOWN       10000 /* 两次浇水最小间隔 10 秒 */
#define IRRIGATION_CHECK_INTERVAL 2000  /* 每 2 秒检测一次 */
#define IRRIGATION_DAILY_LIMIT    5     /* 每日最大浇水次数 */

int  irrigation_init(void);
void irrigation_start(void);
void irrigation_stop(void);
void irrigation_pump_on(void);
void irrigation_pump_off(void);
int  irrigation_pump_is_running(void);

#endif /* __IRRIGATION_H */

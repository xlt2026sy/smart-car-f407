#ifndef __BLUETOOTH_H
#define __BLUETOOTH_H

int  bt_init(void);                    /* 只做初始化(uart3 行接收 + 传感器), 不创建任务 */
int  bt_send_string(const char *str);
void bt_notify_disease(int cross_num, int class_id, int confidence, const char *label);
void bt_notify_sensor(void);
void bt_request_sensor_report(void);   /* 让 task_bt_sensor 下一轮立刻补报一次 $S */

void task_bt_sensor(void *arg);        /* 周期上报任务体 (由 app_main 创建) */
void task_bt_cmd(void *arg);           /* 命令解析任务体 (由 app_main 创建) */

#endif /* __BLUETOOTH_H */

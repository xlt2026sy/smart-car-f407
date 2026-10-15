#ifndef __BLUETOOTH_H
#define __BLUETOOTH_H

int  bt_init(void);
int  bt_send_string(const char *str);
void bt_notify_disease(int cross_num, int class_id, int confidence, const char *label);
void bt_notify_sensor(void);
int  bt_start(void);

#endif /* __BLUETOOTH_H */

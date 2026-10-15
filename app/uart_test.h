#ifndef __UART_TEST_H
#define __UART_TEST_H

/*
 * 测试版本固件入口：启动串口回显任务。
 * 仅在编译宏 UART_TEST_MODE 打开时参与构建。
 * 测试版本下 app_start() 只调它，不启动 oled/bt/irrigation/auto_nav。
 */
void uart_test_start(void);

#endif /* __UART_TEST_H */

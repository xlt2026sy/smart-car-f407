#ifndef __OLED_H
#define __OLED_H

#include "esp32_cam.h"

void oled_display(void);
void oled_refresh_values(void);
void oled_show_disease_result(const struct disease_result *result);
void oled_show_disease_waiting(void);
void oled_show_disease_error(void);

#endif /* __OLED_H */

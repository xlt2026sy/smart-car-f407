#ifndef __ESP32_CAM_H
#define __ESP32_CAM_H

#include <stdint.h>

/* 注意: 本头文件不 include board.h —— 避免 DBG_TAG 重复定义 */

/* ESP32 回传的识别结果 */
struct disease_result {
    int  class_id;
    int  confidence;
    char label[32];
};

#define ESP_TIMEOUT  (-2)   /* 拍照响应超时 (和普通 ERROR=-1 区分) */

int  esp32_cam_init(void);
void esp32_cam_deinit(void);
int  esp32_cam_capture(struct disease_result *result, int32_t timeout_ms);
int  esp32_cam_is_ready(void);

#endif /* __ESP32_CAM_H */

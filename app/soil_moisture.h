#ifndef __SOIL_MOISTURE_H
#define __SOIL_MOISTURE_H

int soil_moisture_init(void);
int soil_moisture_read(void);   /* 0-100%，失败 -1 */

#endif /* __SOIL_MOISTURE_H */

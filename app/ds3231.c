#include "ds3231.h"
#define DBG_TAG "ds3231"
#include "board.h"
#include "i2c.h"

static uint8_t dec2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }
static uint8_t bcd2dec(uint8_t v) { return ((v >> 4) * 10) + (v & 0x0F); }

int ds3231_init(void)
{
    if (i2c1_init() != OK) return -1;

    uint8_t buf[7];
    if (I2C_read_regs(DS3231_ADDR, 0x00, buf, 7) != OK) {
        LOG_E("DS3231 not found at 0x%02X", DS3231_ADDR);
        return -1;
    }
    LOG_I("DS3231 init OK at 0x%02X", DS3231_ADDR);
    return 0;
}

int ds3231_read_time(ds3231_time_t *t)
{
    uint8_t buf[7];
    if (t == NULL) return -1;
    if (I2C_read_regs(DS3231_ADDR, 0x00, buf, 7) != OK) return -1;

    t->sec   = bcd2dec(buf[0] & 0x7F);
    t->min   = bcd2dec(buf[1] & 0x7F);
    t->hour  = bcd2dec(buf[2] & 0x3F);   /* 24h */
    t->day   = bcd2dec(buf[4] & 0x3F);
    t->month = bcd2dec(buf[5] & 0x1F);
    t->year  = bcd2dec(buf[6]) + 2000;
    return 0;
}

int ds3231_set_time(const ds3231_time_t *t)
{
    uint8_t buf[7];
    if (t == NULL) return -1;

    buf[0] = dec2bcd(t->sec);
    buf[1] = dec2bcd(t->min);
    buf[2] = dec2bcd(t->hour);
    buf[3] = 1;                          /* day-of-week 忽略 */
    buf[4] = dec2bcd(t->day);
    buf[5] = dec2bcd(t->month);
    buf[6] = dec2bcd(t->year - 2000);

    return I2C_write_regs(DS3231_ADDR, 0x00, buf, 7) == OK ? 0 : -1;
}

float ds3231_read_temp(void)
{
    uint8_t buf[2];
    if (I2C_read_regs(DS3231_ADDR, 0x11, buf, 2) != OK) return -999.0f;

    float temp = (int8_t)buf[0] + (buf[1] >> 6) * 0.25f;
    return temp;
}

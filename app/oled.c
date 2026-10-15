#include "oled.h"
#define DBG_TAG "oled"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "i2c.h"
#include "one_wire.h"
#include "adc.h"
#include "soil_moisture.h"
#include "rain_sensor.h"
#include "disease_inspect.h"
#include "code_lib.h"

#define OLED_ADDR       0x3c

#define BAT_ADC_CH      ADC_CHANNEL_6   /* PA6 电池电压 */
#define REFER_VOLTAGE   330             /* 3.30V, 单位 0.01V */
#define CONVERT_BITS    12

/* I2C 就绪标志（替代 RT-Thread 的 rt_device_find 返回指针） */
static int g_i2c_ready = 0;

void OLED_WriteCmd(uint8_t cmd)
{
    I2C_write(OLED_ADDR, 0x00, cmd);
}

void OLED_WriteDat(uint8_t dat)
{
    I2C_write(OLED_ADDR, 0x40, dat);
}

void OLED_Init(void)
{
   OLED_WriteCmd(0xAE);
   OLED_WriteCmd(0x20);
   OLED_WriteCmd(0x00);
   OLED_WriteCmd(0xb0);
   OLED_WriteCmd(0xc8);
   OLED_WriteCmd(0x00);
   OLED_WriteCmd(0x10);
   OLED_WriteCmd(0x40);
   OLED_WriteCmd(0x81);
   OLED_WriteCmd(0xff);
   OLED_WriteCmd(0xa1);
   OLED_WriteCmd(0xa6);
   OLED_WriteCmd(0xa8);
   OLED_WriteCmd(0x3F);
   OLED_WriteCmd(0xa4);
   OLED_WriteCmd(0xd3);
   OLED_WriteCmd(0x00);
   OLED_WriteCmd(0xd5);
   OLED_WriteCmd(0xf0);
   OLED_WriteCmd(0xd9);
   OLED_WriteCmd(0x22);
   OLED_WriteCmd(0xda);
   OLED_WriteCmd(0x12);
   OLED_WriteCmd(0xdb);
   OLED_WriteCmd(0x20);
   OLED_WriteCmd(0x8d);
   OLED_WriteCmd(0x14);
   OLED_WriteCmd(0xaf);
}

void OLED_SetPos(unsigned char x, unsigned char y)
{
    OLED_WriteCmd(0xb0+y);
    OLED_WriteCmd(((x&0xf0)>>4)|0x10);
    OLED_WriteCmd((x&0x0f)|0x01);
}

void OLED_Fill(unsigned char fill_Data)
{
    unsigned char m,n;
    for(m=0;m<8;m++)
    {
        OLED_WriteCmd(0xb0+m);
        OLED_WriteCmd(0x00);
        OLED_WriteCmd(0x10);
        for(n=0;n<128;n++)
        {
            OLED_WriteDat(fill_Data);
        }
    }
}

void OLED_CLS(void)
{
    OLED_Fill(0x00);
}

void OLED_ON(void)
{
    OLED_WriteCmd(0X8D);
    OLED_WriteCmd(0X14);
    OLED_WriteCmd(0XAF);
}

void OLED_OFF(void)
{
    OLED_WriteCmd(0X8D);
    OLED_WriteCmd(0X10);
    OLED_WriteCmd(0XAE);
}

void OLED_ShowCN(unsigned char x, unsigned char y, unsigned char N)
{
    unsigned int col=0;
    for(int row = 0; row < 2; row++){
        OLED_SetPos(x, y+row);
        for(col = 0;col < 16;col++)
        {
            OLED_WriteDat(F16x16[2*N+row][col]);
        }
    }
}

void OLED_ShowCN_14(unsigned char x, unsigned char y, unsigned char N)
{
    unsigned int col=0;
    for(int row = 0; row < 2; row++){
        OLED_SetPos(x, y+row);
        for(col = 0;col < 14;col++)
        {
            OLED_WriteDat(F14x16[2*N+row][col]);
        }
    }
}

void OLED_ShowCN8(unsigned char x, unsigned char y, unsigned char N)
{
    int col;
    OLED_SetPos(x, y);
    for (col = 0; col < 16; col++)
        OLED_WriteDat(F16x16[2*N][col]);
}

/* 8x16 大数字/符号 (参考项目的编码方式, 上下两页) */
void OLED_ShowNum(unsigned char x, unsigned char y, unsigned char num)
{
    int j;
    OLED_SetPos(x,y);
    for(j=0;j<8;j++)
        OLED_WriteDat(F8x16[num][j]);
    OLED_SetPos(x,y+1);
    for(j=0;j<8;j++)
        OLED_WriteDat(F8x16[num][j+8]);
}

/* 8x8 单页数字/符号 */
void OLED_ShowNum8(unsigned char x, unsigned char y, unsigned char num)
{
    int j;
    OLED_SetPos(x, y);
    for (j = 0; j < 8; j++)
        OLED_WriteDat(F8x8[num][j]);
}

/* 8x8 字符串 (A-Z, 0-9, .%: ) */
void OLED_ShowStr8(unsigned char x, unsigned char y, const char *str)
{
    int j;
    while (*str) {
        char c = *str;
        int idx = -1;

        if (c >= '0' && c <= '9')
            idx = c - '0';
        else if (c == '.')
            idx = 10;
        else if (c == '%')
            idx = 12;
        else if (c == ':')
            idx = 14;
        else if (c >= 'A' && c <= 'Z')
            idx = 17 + (c - 'A');

        if (idx >= 0) {
            OLED_SetPos(x, y);
            for (j = 0; j < 8; j++)
                OLED_WriteDat(F8x8[idx][j]);
        } else if (c == ' ') {
            OLED_SetPos(x, y);
            for (j = 0; j < 8; j++)
                OLED_WriteDat(0x00);
        }
        x += 8;
        str++;
    }
}

/* 按位显示整数, 右对齐 (参考项目的逐位放置方式) */
/* x_lsb=个位所在列, y=页, val=数值 */
static void oled_show_int_r(unsigned char x_lsb, unsigned char y, int val)
{
    if (val < 0) val = 0;
    if (val > 99999) val = 99999;

    OLED_ShowNum8(x_lsb, y, val % 10);
    if (val >= 10)    OLED_ShowNum8(x_lsb - 8,  y, (val / 10) % 10);
    if (val >= 100)   OLED_ShowNum8(x_lsb - 16, y, (val / 100) % 10);
    if (val >= 1000)  OLED_ShowNum8(x_lsb - 24, y, (val / 1000) % 10);
    if (val >= 10000) OLED_ShowNum8(x_lsb - 32, y, (val / 10000) % 10);
}

/* DS18B20 读取原始温度值, 返回 0.0625°C 单位的整数 */
static int ds18b20_read_raw(void)
{
    uint8_t tl, th;

    bus_rst(DS18B20_OW);
    if (!bus_ack(DS18B20_OW)) return -9999;

    bus_write_byte(DS18B20_OW, 0xCC);
    bus_write_byte(DS18B20_OW, 0x44);
    vTaskDelay(pdMS_TO_TICKS(750));

    bus_rst(DS18B20_OW);
    if (!bus_ack(DS18B20_OW)) return -9999;

    bus_write_byte(DS18B20_OW, 0xCC);
    bus_write_byte(DS18B20_OW, 0xBE);
    tl = bus_read_byte(DS18B20_OW);
    th = bus_read_byte(DS18B20_OW);

    return ((int)(int8_t)th << 8) | tl;
}

/* ---- 两页中文显示 + 5 秒切换 ---- */

#define PAGE_SWITCH_MS     5000           /* 页面切换间隔 */

/* F16x16 汉字索引 */
#define CN_DIAN  0   /* 电 */
#define CN_YA    1   /* 压 */
#define CN_WEN   2   /* 温 */
#define CN_DU    3   /* 度 */
#define CN_JIAN  7   /* 检 */
#define CN_CE    8   /* 测 */
#define CN_BING 12   /* 病 */
#define CN_HAI  13   /* 害 */
#define CN_TU   16   /* 土 */
#define CN_RANG 17   /* 壤 */
#define CN_SHI  18   /* 湿 */
#define CN_SHI2 23   /* 是 */
#define CN_FOU  24   /* 否 */
#define CN_XIA  25   /* 下 */
#define CN_YU   26   /* 雨 */

static int g_current_page = 0;
static TickType_t g_page_switch_tick = 0;
static int g_page_redraw = 1;  /* 切页后需全屏重绘 */

/* ---- 清除某页的某列范围 (两页) ---- */
static void oled_clear_area(unsigned char x, unsigned char y, unsigned char w)
{
    unsigned char i;
    for (i = 0; i < w; i++) {
        OLED_SetPos(x + i, y);
        OLED_WriteDat(0x00);
        OLED_SetPos(x + i, y + 1);
        OLED_WriteDat(0x00);
    }
}

/* ---- Page 0: 电压 / 温度 / 土壤湿度 ---- */

/* 绘制 Page 0 中文标签 (仅切页时调用) */
static void draw_page0_labels(void)
{
    /* Row 1 (pg0-1): 电压 */
    OLED_ShowCN(0, 0, CN_DIAN);
    OLED_ShowCN(16, 0, CN_YA);
    oled_clear_area(32, 0, 96);

    /* Row 2 (pg2-3): 温度 */
    OLED_ShowCN(0, 2, CN_WEN);
    OLED_ShowCN(16, 2, CN_DU);
    oled_clear_area(32, 2, 96);

    /* Row 3 (pg4-5): 土壤湿度 */
    OLED_ShowCN(0, 4, CN_TU);
    OLED_ShowCN(16, 4, CN_RANG);
    OLED_ShowCN(32, 4, CN_SHI);
    OLED_ShowCN(48, 4, CN_DU);
    oled_clear_area(64, 4, 64);
}

/* 刷新 Page 0 数值 (每 1 秒调用) */
static void refresh_page0_values(void)
{
    /* Row 1: 电压 (X.XX V) */
    uint32_t value = adc_read(BAT_ADC_CH);
    if (value != 0xFFFFFFFF) {
        uint32_t vol = value * REFER_VOLTAGE / (1UL << CONVERT_BITS);
        uint32_t battery_vol = vol * 133 / 33 + 70;  /* cV */

        oled_clear_area(40, 0, 56);
        OLED_ShowNum(40, 0, battery_vol / 100);
        OLED_ShowNum(48, 0, 10);             /* . */
        OLED_ShowNum(56, 0, (battery_vol / 10) % 10);
        OLED_ShowNum(64, 0, battery_vol % 10);
        OLED_ShowNum(72, 0, 11);             /* V */
    }

    /* Row 2: 温度 (XX.X) */
    {
        int raw = ds18b20_read_raw();
        if (raw > -999) {
            int sign = 0;
            if (raw < 0) { raw = -raw; sign = 1; }
            int tenths = (raw * 10 + 8) / 16;
            oled_clear_area(40, 2, 40);
            if (sign) {
                OLED_ShowNum(40, 2, 10);  /* '.' 代负号 */
                OLED_ShowNum(48, 2, (tenths / 10) % 10);
            } else {
                if (tenths >= 100)
                    OLED_ShowNum(40, 2, (tenths / 100) % 10);
                OLED_ShowNum(48, 2, (tenths / 10) % 10);
            }
            OLED_ShowNum(56, 2, 10);           /* . */
            OLED_ShowNum(64, 2, tenths % 10);
        }
    }

    /* Row 3: 土壤湿度 (%) */
    {
        int m = soil_moisture_read();
        if (m >= 0) {
            if (m > 99) m = 99;
            oled_clear_area(72, 4, 40);
            OLED_ShowNum(72, 4, m / 10);
            OLED_ShowNum(80, 4, m % 10);
            OLED_ShowNum(88, 4, 12);  /* % 8x16 */
        }
    }
}

/* ---- Page 1: 是否下雨 / 病害检测 ---- */

/* 绘制 Page 1 中文标签 (仅切页时调用) */
static void draw_page1_labels(void)
{
    /* Row 1 (pg0-1): 是否下雨 */
    OLED_ShowCN(0, 0, CN_SHI2);
    OLED_ShowCN(16, 0, CN_FOU);
    OLED_ShowCN(32, 0, CN_XIA);
    OLED_ShowCN(48, 0, CN_YU);
    oled_clear_area(64, 0, 64);

    /* Row 2 (pg2-3): 病害检测 */
    OLED_ShowCN(0, 2, CN_BING);
    OLED_ShowCN(16, 2, CN_HAI);
    OLED_ShowCN(32, 2, CN_JIAN);
    OLED_ShowCN(48, 2, CN_CE);
    oled_clear_area(64, 2, 64);
}

static struct disease_result g_disease_cache;
static int g_disease_valid = 0;

/* 刷新 Page 1 信息 (每 1 秒调用) */
static void refresh_page1_values(void)
{
    // 是否下雨 (ADC PA1 模拟检测)
    oled_clear_area(72, 0, 40);
    if (rain_is_detected()) {
        OLED_ShowCN(72, 0, CN_SHI2);  /* 是 */
    } else {
        OLED_ShowCN(72, 0, CN_FOU);   /* 否 */
    }

    // 病害信息: 显示 ID:X 和 Y%
    oled_clear_area(72, 2, 56);
    int cls = disease_get_class();
    int cnf = disease_get_confidence();
    if (cls >= 0) {
        OLED_ShowStr8(72, 2, "ID");
        OLED_ShowNum8(88, 2, cls);
        if (cnf >= 100) {
            OLED_ShowNum8(96, 2, 1);
            OLED_ShowNum8(104, 2, 0);
            OLED_ShowNum8(112, 2, 0);
        } else if (cnf >= 10) {
            OLED_ShowNum8(96, 2, cnf / 10);
            OLED_ShowNum8(104, 2, cnf % 10);
        } else {
            OLED_ShowNum8(96, 2, cnf);
        }
        OLED_ShowNum8(cnf >= 100 ? 120 : (cnf >= 10 ? 112 : 104), 2, 12);  /* % */
    } else {
        OLED_ShowStr8(72, 2, "NONE");
    }
}

/* ---- 页面切换 ---- */
static void switch_page(void)
{
    g_current_page = !g_current_page;
    g_page_switch_tick = xTaskGetTickCount();
    g_page_redraw = 1;
    OLED_CLS();

    if (g_current_page == 0) {
        draw_page0_labels();
        refresh_page0_values();
    } else {
        draw_page1_labels();
        refresh_page1_values();
    }
    g_page_redraw = 0;
}

/* ---- 公开接口 ---- */

void oled_display(void)
{
    if (i2c1_init() != OK) {
        LOG_E("OLED I2C init failed");
        g_i2c_ready = 0;
        return;
    }
    g_i2c_ready = 1;

    OLED_Init();
    OLED_Fill(0xFF);
    OLED_Fill(0x00);

    soil_moisture_init();

    /* 从 Page 0 开始 */
    g_current_page = 0;
    g_page_switch_tick = xTaskGetTickCount();
    draw_page0_labels();
    g_page_redraw = 0;
}

void oled_refresh_values(void)
{
    if (!g_i2c_ready) return;

    /* 每 5 秒切页 */
    if ((xTaskGetTickCount() - g_page_switch_tick) >=
        pdMS_TO_TICKS(PAGE_SWITCH_MS)) {
        switch_page();
        return;
    }

    /* 刷新当前页数值 */
    if (g_current_page == 0) {
        refresh_page0_values();
    } else {
        refresh_page1_values();
    }
}

/* 外部更新病害结果 */
void oled_show_disease_result(const struct disease_result *result)
{
    if (result == NULL) return;
    g_disease_cache = *result;
    g_disease_valid = 1;
}

void oled_show_disease_waiting(void)
{
    g_disease_valid = 0;
}

void oled_show_disease_error(void)
{
    g_disease_valid = 0;
}

/* 保留密码显示接口 (password_lock 依赖) */
void oled_show_password(const char *buf, int len)
{
    int i;
    if (!g_i2c_ready) return;
    for (i = 0; i < 4; i++) {
        OLED_SetPos(24 + i * 24, 7);
        if (i < len && buf[i] >= '0' && buf[i] <= '9') {
            OLED_ShowNum(24 + i * 24, 7, buf[i] - '0');
        }
    }
}

void oled_password_done(void)
{
    int j;
    if (!g_i2c_ready) return;
    OLED_SetPos(0, 7);
    for (j = 0; j < 128; j++) OLED_WriteDat(0x00);
}

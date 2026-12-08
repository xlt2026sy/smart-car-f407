 #include "i2c.h"
#define DBG_TAG "i2c"
#include "board.h"

static I2C_HandleTypeDef hi2c1;
static int i2c_inited = 0;

/* ==================== 底层配置 (已写好) ==================== */
int i2c1_init(void)
{
    if (i2c_inited) return OK;

    __HAL_RCC_I2C1_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* PB6=SCL PB7=SDA, AF4
     * 开漏 (AF_OD)! 多设备共享总线, 谁都不能主动推高,
     * 只能拉低或松手, 靠上拉电阻把线拉回高电平 */
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode      = GPIO_MODE_AF_OD;
    gpio.Pull      = GPIO_PULLUP;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF4_I2C1;
    gpio.Pin       = GPIO_PIN_6 | GPIO_PIN_7;
    HAL_GPIO_Init(GPIOB, &gpio);

    hi2c1.Instance             = I2C1;
    hi2c1.Init.ClockSpeed      = 100000;                     /* 100kHz 标准模式 */
    hi2c1.Init.DutyCycle       = I2C_DUTYCYCLE_2;            /* 只有快模式才用得上 */
    hi2c1.Init.OwnAddress1     = 0;                          /* 主机不需要自身地址 */
    hi2c1.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2     = 0;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;
    HAL_I2C_Init(&hi2c1);

    i2c_inited = 1;
    LOG_I("I2C1 init: PB6/PB7 100kHz");
    return OK;
}

/* ==================== 裸传输范例 (已写好, 给你对照) ==================== */
/* 没有"寄存器"概念, 只是把 2 个字节发出去: ctrl 在前, data 在后
 * SSD1306 就靠它: ctrl=0x00 -> 后面是命令; ctrl=0x40 -> 后面是数据 */
int I2C_write(uint8_t addr, uint8_t ctrl, uint8_t data)
{
    uint8_t buf[2] = { ctrl, data };
    if (HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)(addr << 1), buf, 2, 100) == HAL_OK)
        return OK;
    return ERROR;
}

/* ==================== 下面这两个你自己写 ==================== */
int I2C_write_regs(uint8_t addr, uint8_t reg, const uint8_t *buf, uint8_t len)
{
    /* TODO: 调 HAL_I2C_Mem_Write, 把 buf 的 len 字节写到设备 addr 的 reg 寄存器
     *   - 设备地址是 8bit 格式: (uint16_t)(addr << 1)
     *   - 别漏了"寄存器地址宽度"那个参数
     *   - 超时给 100
     *   - HAL_OK -> return OK; 否则 return ERROR
     */
    if (HAL_I2C_Mem_Write(&hi2c1,(uint16_t)(addr << 1), reg, 1, buf, len, 100) == HAL_OK)
        return OK;
    return ERROR;
}

int I2C_read_regs(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t len)
{
    /* TODO: 调 HAL_I2C_Mem_Read, 从设备 addr 的 reg 寄存器开始读 len 字节到 buf
     *   参数和上面那个是对称的, 自己想
     */
    if (HAL_I2C_Men_Read(&hi2c1,(uint16_t)(addr << 1),reg,1,buf,len,100) == HAL_OK)
        return OK;
    return ERROR;
}

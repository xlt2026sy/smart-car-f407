#include "i2c.h"
#define DBG_TAG "i2c"
#include "board.h"
#include "stm32f4xx_hal_i2c.h"
static I2C_HandleTypeDef hi2c1;
static int i2c_inited = 0;

int i2c1_init(void)
{
    if (i2c_inited) return OK;

    __HAL_RCC_I2C1_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* PB6=SCL PB7=SDA, AF4 */
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_OD;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF4_I2C1;
    gpio.Pin = GPIO_PIN_6 | GPIO_PIN_7;
    HAL_GPIO_Init(GPIOB, &gpio);

    hi2c1.Instance = I2C1;
    hi2c1.Init.ClockSpeed      = 100000;
    hi2c1.Init.DutyCycle       = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1     = 0;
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

int I2C_write(uint8_t addr, uint8_t ctrl, uint8_t data)
{
    uint8_t buf[2] = { ctrl, data };
    if (HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)(addr << 1), buf, 2, 100) == HAL_OK)
        return OK;
    return ERROR;
}

int I2C_read_regs(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t len)
{
    if (HAL_I2C_Mem_Read(&hi2c1, (uint16_t)(addr << 1), reg,
                         I2C_MEMADD_SIZE_8BIT, buf, len, 100) == HAL_OK)
        return OK;
    return ERROR;
}

int I2C_write_regs(uint8_t addr, uint8_t reg, const uint8_t *buf, uint8_t len)
{
    if (HAL_I2C_Mem_Write(&hi2c1, (uint16_t)(addr << 1), reg,
                          I2C_MEMADD_SIZE_8BIT, (uint8_t *)buf, len, 100) == HAL_OK)
        return OK;
    return ERROR;
}

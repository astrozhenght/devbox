#include "platform_eeprom_i2c.h"
#include "FreeRTOS.h"
#include "task.h"

static I2C_HandleTypeDef eeprom_i2c;

HAL_StatusTypeDef platform_eeprom_i2c_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_I2C1_CLK_ENABLE();
    __HAL_RCC_I2C1_FORCE_RESET();
    __HAL_RCC_I2C1_RELEASE_RESET();
    gpio.Pin = GPIO_PIN_8 | GPIO_PIN_9;
    gpio.Mode = GPIO_MODE_OUTPUT_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8 | GPIO_PIN_9, GPIO_PIN_SET);
    HAL_GPIO_Init(GPIOB, &gpio);
    vTaskDelay(pdMS_TO_TICKS(1));
    // MCU 在字节中途复位后，用最多九个时钟释放 SDA，再生成 STOP。
    for (unsigned i = 0; i < 9 && HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_9) == GPIO_PIN_RESET; i++)
    {
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, GPIO_PIN_RESET);
        vTaskDelay(pdMS_TO_TICKS(1));
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, GPIO_PIN_SET);
        vTaskDelay(pdMS_TO_TICKS(1));
        if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_8) == GPIO_PIN_RESET) return HAL_ERROR;
    }
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8 | GPIO_PIN_9, GPIO_PIN_RESET);
    vTaskDelay(pdMS_TO_TICKS(1));
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, GPIO_PIN_SET);
    vTaskDelay(pdMS_TO_TICKS(1));
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_9, GPIO_PIN_SET);
    vTaskDelay(pdMS_TO_TICKS(1));
    if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_8) == GPIO_PIN_RESET ||
        HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_9) == GPIO_PIN_RESET) return HAL_ERROR;
    gpio.Mode = GPIO_MODE_AF_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &gpio);

    // 根据实际内核时钟计算标准模式时序；两个半周期均不少于 5us。
    // 本工程 HAL 的 GetPeriphCLKFreq 不支持 I2C，必须按实际时钟源读取。
    uint32_t clock = 0;
    switch (__HAL_RCC_GET_I2C1_SOURCE())
    {
    case RCC_I2C123CLKSOURCE_D2PCLK1:
        clock = HAL_RCC_GetPCLK1Freq();
        break;
    case RCC_I2C123CLKSOURCE_HSI:
        clock = HSI_VALUE >> ((RCC->CR & RCC_CR_HSIDIV) >> RCC_CR_HSIDIV_Pos);
        break;
    case RCC_I2C123CLKSOURCE_CSI:
        clock = CSI_VALUE;
        break;
    case RCC_I2C123CLKSOURCE_PLL3:
    {
        PLL3_ClocksTypeDef pll;
        HAL_RCCEx_GetPLL3ClockFreq(&pll);
        clock = pll.PLL3_R_Frequency;
        break;
    }
    default: return HAL_ERROR;
    }
    if (clock == 0U) return HAL_ERROR;
    uint32_t divider = (clock + 7999999U) / 8000000U;
    if (divider > 16U) divider = 16U;
    if (divider == 0U) return HAL_ERROR;
    uint32_t tick_ns = (uint32_t)((1000000000ULL * divider) / clock);
    if (tick_ns < 63U) return HAL_ERROR;
    uint32_t half = (5000U + tick_ns - 1U) / tick_ns;
    uint32_t setup = (1000U + tick_ns - 1U) / tick_ns;
    uint32_t hold = (500U + tick_ns - 1U) / tick_ns;
    eeprom_i2c.Instance = I2C1;
    eeprom_i2c.Init.Timing = ((divider - 1U) << 28) | ((setup - 1U) << 20) |
        (hold << 16) | ((half - 1U) << 8) | (half - 1U);
    eeprom_i2c.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    if (HAL_I2C_Init(&eeprom_i2c) != HAL_OK) return HAL_ERROR;
    if (HAL_I2CEx_ConfigAnalogFilter(&eeprom_i2c, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
        return HAL_ERROR;
    return HAL_I2CEx_ConfigDigitalFilter(&eeprom_i2c, 0);
}

HAL_StatusTypeDef platform_eeprom_i2c_read(uint8_t address, uint8_t offset, uint8_t *data, uint16_t size)
{
    // HAL 接收左移后的地址，24C08 块内地址只有一个字节。
    // HAL 超时包含任务被 UI 抢占的时间，不能只按线上的传输时间设置。
    return HAL_I2C_Mem_Read(&eeprom_i2c, (uint16_t)address << 1, offset,
                            I2C_MEMADD_SIZE_8BIT, data, size, 250);
}

HAL_StatusTypeDef platform_eeprom_i2c_write(uint8_t address, uint8_t offset, const uint8_t *data, uint16_t size)
{
    return HAL_I2C_Mem_Write(&eeprom_i2c, (uint16_t)address << 1, offset,
                             I2C_MEMADD_SIZE_8BIT, (uint8_t *)data, size, 250);
}

HAL_StatusTypeDef platform_eeprom_i2c_ready(uint8_t address)
{
    return HAL_I2C_IsDeviceReady(&eeprom_i2c, (uint16_t)address << 1, 1, 2);
}

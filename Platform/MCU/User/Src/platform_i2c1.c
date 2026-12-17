#include "platform_i2c1.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

// SHT30 和 24C08 共用 I2C1 总线。
#define I2C1_BUS_HZ 50000U

static I2C_HandleTypeDef shared_i2c;
static StaticSemaphore_t bus_mutex_storage;
static SemaphoreHandle_t bus_mutex;
static bool initialized;

bool platform_i2c1_prepare(void)
{
    // 调度前创建一次静态互斥锁，不在此处操作硬件。
    if (bus_mutex == NULL)
        bus_mutex = xSemaphoreCreateMutexStatic(&bus_mutex_storage);
    return bus_mutex != NULL;
}

static void i2c1_delay_ms(uint32_t delay_ms)
{
    if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING)
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    else
        HAL_Delay(delay_ms);
}

static HAL_StatusTypeDef i2c1_hardware_init(void)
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
    i2c1_delay_ms(1);
    // MCU 在字节中途复位后，用最多九个时钟释放 SDA，再生成 STOP。
    for (unsigned i = 0; i < 9 && HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_9) == GPIO_PIN_RESET; i++)
    {
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, GPIO_PIN_RESET);
        i2c1_delay_ms(1);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, GPIO_PIN_SET);
        i2c1_delay_ms(1);
        if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_8) == GPIO_PIN_RESET) return HAL_ERROR;
    }
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8 | GPIO_PIN_9, GPIO_PIN_RESET);
    i2c1_delay_ms(1);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, GPIO_PIN_SET);
    i2c1_delay_ms(1);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_9, GPIO_PIN_SET);
    i2c1_delay_ms(1);
    if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_8) == GPIO_PIN_RESET ||
        HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_9) == GPIO_PIN_RESET) return HAL_ERROR;
    gpio.Mode = GPIO_MODE_AF_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &gpio);

    // 根据实际内核时钟和目标总线速率计算标准模式时序。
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
    const uint32_t half_ns = 500000000U / I2C1_BUS_HZ;
    uint32_t half = (half_ns + tick_ns - 1U) / tick_ns;
    uint32_t setup = (1000U + tick_ns - 1U) / tick_ns;
    uint32_t hold = (500U + tick_ns - 1U) / tick_ns;
    shared_i2c.Instance = I2C1;
    shared_i2c.Init.Timing = ((divider - 1U) << 28) | ((setup - 1U) << 20) |
        (hold << 16) | ((half - 1U) << 8) | (half - 1U);
    shared_i2c.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    if (HAL_I2C_Init(&shared_i2c) != HAL_OK) return HAL_ERROR;
    if (HAL_I2CEx_ConfigAnalogFilter(&shared_i2c, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
        return HAL_ERROR;
    return HAL_I2CEx_ConfigDigitalFilter(&shared_i2c, 0);
}

// 启动前无任务并发；运行后持锁覆盖初始化和完整 HAL 事务。
static bool i2c1_lock(bool *locked)
{
    *locked = false;
    BaseType_t state = xTaskGetSchedulerState();
    if (state == taskSCHEDULER_NOT_STARTED)
        return platform_i2c1_prepare();
    if (state != taskSCHEDULER_RUNNING || bus_mutex == NULL) return false;
    if (xSemaphoreTake(bus_mutex, pdMS_TO_TICKS(300)) != pdTRUE) return false;
    *locked = true;
    return true;
}

static void i2c1_unlock(bool locked)
{
    if (locked) xSemaphoreGive(bus_mutex);
}

static HAL_StatusTypeDef i2c1_ensure_initialized(void)
{
    if (initialized) return HAL_OK;
    HAL_StatusTypeDef status = i2c1_hardware_init();
    initialized = status == HAL_OK;
    return status;
}

HAL_StatusTypeDef platform_i2c1_init(void)
{
    bool locked;
    if (!i2c1_lock(&locked)) return HAL_BUSY;
    HAL_StatusTypeDef status = i2c1_ensure_initialized();
    i2c1_unlock(locked);
    return status;
}

// 超时或忙状态触发下次访问恢复；器件正常 NACK 不应触发 I2C1 复位。
static void i2c1_complete(HAL_StatusTypeDef status, bool locked, bool ready_probe)
{
    uint32_t errors = shared_i2c.ErrorCode;
    // H7 HAL 的阻塞接口也会用 HAL_ERROR 返回超时，必须同时检查 ErrorCode。
    // IsDeviceReady 将正常写周期 NACK 记为 TIMEOUT，探测时不能据此反复复位总线。
    if (status == HAL_TIMEOUT || status == HAL_BUSY ||
        (status == HAL_ERROR &&
         ((errors & (HAL_I2C_ERROR_BERR | HAL_I2C_ERROR_ARLO)) != 0U ||
          (!ready_probe && (errors & HAL_I2C_ERROR_TIMEOUT) != 0U))))
        initialized = false;
    i2c1_unlock(locked);
}

HAL_StatusTypeDef platform_i2c1_transmit(uint8_t address, const uint8_t *data, uint16_t size)
{
    if (address > 0x7FU || data == NULL || size == 0U) return HAL_ERROR;
    bool locked;
    if (!i2c1_lock(&locked)) return HAL_BUSY;
    HAL_StatusTypeDef status = i2c1_ensure_initialized();
    if (status == HAL_OK)
        status = HAL_I2C_Master_Transmit(&shared_i2c, (uint16_t)address << 1, (uint8_t *)data, size, 250);
    i2c1_complete(status, locked, false);
    return status;
}

HAL_StatusTypeDef platform_i2c1_receive(uint8_t address, uint8_t *data, uint16_t size)
{
    if (address > 0x7FU || data == NULL || size == 0U) return HAL_ERROR;
    bool locked;
    if (!i2c1_lock(&locked)) return HAL_BUSY;
    HAL_StatusTypeDef status = i2c1_ensure_initialized();
    if (status == HAL_OK)
        status = HAL_I2C_Master_Receive(&shared_i2c, (uint16_t)address << 1, data, size, 250);
    i2c1_complete(status, locked, false);
    return status;
}

HAL_StatusTypeDef platform_i2c1_mem_read(uint8_t address, uint8_t offset, uint8_t *data, uint16_t size)
{
    if (address > 0x7FU || data == NULL || size == 0U) return HAL_ERROR;
    bool locked;
    if (!i2c1_lock(&locked)) return HAL_BUSY;
    HAL_StatusTypeDef status = i2c1_ensure_initialized();
    if (status == HAL_OK)
        status = HAL_I2C_Mem_Read(&shared_i2c, (uint16_t)address << 1, offset, I2C_MEMADD_SIZE_8BIT, data, size, 250);
    i2c1_complete(status, locked, false);
    return status;
}

HAL_StatusTypeDef platform_i2c1_mem_write(uint8_t address, uint8_t offset, const uint8_t *data, uint16_t size)
{
    if (address > 0x7FU || data == NULL || size == 0U) return HAL_ERROR;
    bool locked;
    if (!i2c1_lock(&locked)) return HAL_BUSY;
    HAL_StatusTypeDef status = i2c1_ensure_initialized();
    if (status == HAL_OK)
        status = HAL_I2C_Mem_Write(&shared_i2c, (uint16_t)address << 1, offset, I2C_MEMADD_SIZE_8BIT, (uint8_t *)data, size, 250);
    i2c1_complete(status, locked, false);
    return status;
}

HAL_StatusTypeDef platform_i2c1_ready(uint8_t address)
{
    if (address > 0x7FU) return HAL_ERROR;
    bool locked;
    if (!i2c1_lock(&locked)) return HAL_BUSY;
    HAL_StatusTypeDef status = i2c1_ensure_initialized();
    if (status == HAL_OK)
        status = HAL_I2C_IsDeviceReady(&shared_i2c, (uint16_t)address << 1, 1, 2);
    i2c1_complete(status, locked, true);
    return status;
}

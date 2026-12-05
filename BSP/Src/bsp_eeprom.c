#include "bsp_eeprom.h"
#include "platform_eeprom_i2c.h"
#include "FreeRTOS.h"
#include "task.h"

bool bsp_eeprom_init(void)
{
    return platform_eeprom_i2c_init() == HAL_OK;
}

static bool valid_range(uint16_t offset, const void *data, uint16_t size)
{
    return data != NULL && offset < BSP_EEPROM_CAPACITY &&
           size <= BSP_EEPROM_CAPACITY - offset;
}

bool bsp_eeprom_read(uint16_t offset, uint8_t *data, uint16_t size)
{
    if (!valid_range(offset, data, size)) return false;
    while (size != 0U)
    {
        // A9/A8 在设备地址中，跨 256 字节必须重新选择块。
        uint16_t count = 256U - (offset & 255U);
        if (count > size) count = size;
        // 缩短每次占用总线的时间，为高优先级 UI 抢占保留超时余量。
        if (count > 64U) count = 64U;
        uint8_t address = 0x50U | (offset >> 8);
        if (platform_eeprom_i2c_read(address, (uint8_t)offset, data, count) != HAL_OK)
            return false;
        offset += count;
        data += count;
        size -= count;
    }
    return true;
}

bool bsp_eeprom_write(uint16_t offset, const uint8_t *data, uint16_t size)
{
    if (!valid_range(offset, data, size)) return false;
    while (size != 0U)
    {
        // 单次写入绝不跨页，避免器件自动回绕覆盖本页开头。
        uint16_t count = BSP_EEPROM_PAGE_SIZE - (offset % BSP_EEPROM_PAGE_SIZE);
        if (count > size) count = size;
        uint8_t address = 0x50U | (offset >> 8);
        if (platform_eeprom_i2c_write(address, (uint8_t)offset, data, count) != HAL_OK)
            return false;
        TickType_t started = xTaskGetTickCount();
        while (platform_eeprom_i2c_ready(address) != HAL_OK)
        {
            if (xTaskGetTickCount() - started >= pdMS_TO_TICKS(15)) return false;
            vTaskDelay(pdMS_TO_TICKS(1));
        }
        offset += count;
        data += count;
        size -= count;
    }
    return true;
}

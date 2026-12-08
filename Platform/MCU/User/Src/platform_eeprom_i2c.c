#include "platform_eeprom_i2c.h"
#include "platform_i2c1.h"

// 保留 EEPROM 上层接口，硬件句柄和互斥统一交给共享 I2C1 平台层。
HAL_StatusTypeDef platform_eeprom_i2c_init(void)
{
    return platform_i2c1_init();
}

HAL_StatusTypeDef platform_eeprom_i2c_read(uint8_t address, uint8_t offset, uint8_t *data, uint16_t size)
{
    return platform_i2c1_mem_read(address, offset, data, size);
}

HAL_StatusTypeDef platform_eeprom_i2c_write(uint8_t address, uint8_t offset, const uint8_t *data, uint16_t size)
{
    return platform_i2c1_mem_write(address, offset, data, size);
}

HAL_StatusTypeDef platform_eeprom_i2c_ready(uint8_t address)
{
    // EEPROM 内部写周期不持锁，每次就绪检测都是独立的短事务。
    return platform_i2c1_ready(address);
}

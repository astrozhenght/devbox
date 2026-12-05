#ifndef PLATFORM_EEPROM_I2C_H
#define PLATFORM_EEPROM_I2C_H
#include "stm32h7xx_hal.h"
HAL_StatusTypeDef platform_eeprom_i2c_init(void);
HAL_StatusTypeDef platform_eeprom_i2c_read(uint8_t address, uint8_t offset, uint8_t *data, uint16_t size);
HAL_StatusTypeDef platform_eeprom_i2c_write(uint8_t address, uint8_t offset, const uint8_t *data, uint16_t size);
HAL_StatusTypeDef platform_eeprom_i2c_ready(uint8_t address);
#endif

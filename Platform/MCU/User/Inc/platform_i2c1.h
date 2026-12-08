#ifndef PLATFORM_I2C1_H
#define PLATFORM_I2C1_H

#include <stdbool.h>
#include "stm32h7xx_hal.h"

// 在创建任务时准备静态互斥锁；实际 GPIO 和外设初始化在首次访问时完成。
bool platform_i2c1_prepare(void);
HAL_StatusTypeDef platform_i2c1_init(void);
// 所有地址均为 7 位地址；左移操作只在平台层执行。
HAL_StatusTypeDef platform_i2c1_transmit(uint8_t address, const uint8_t *data, uint16_t size);
HAL_StatusTypeDef platform_i2c1_receive(uint8_t address, uint8_t *data, uint16_t size);
HAL_StatusTypeDef platform_i2c1_mem_read(uint8_t address, uint8_t offset, uint8_t *data, uint16_t size);
HAL_StatusTypeDef platform_i2c1_mem_write(uint8_t address, uint8_t offset, const uint8_t *data, uint16_t size);
HAL_StatusTypeDef platform_i2c1_ready(uint8_t address);

#endif

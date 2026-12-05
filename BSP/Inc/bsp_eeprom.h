#ifndef BSP_EEPROM_H
#define BSP_EEPROM_H
#include <stdbool.h>
#include <stdint.h>
#define BSP_EEPROM_CAPACITY 1024U
#define BSP_EEPROM_PAGE_SIZE 16U
// 仅由配置任务串行调用，接口不允许中断上下文访问。
bool bsp_eeprom_init(void);
bool bsp_eeprom_read(uint16_t offset, uint8_t *data, uint16_t size);
bool bsp_eeprom_write(uint16_t offset, const uint8_t *data, uint16_t size);
#endif

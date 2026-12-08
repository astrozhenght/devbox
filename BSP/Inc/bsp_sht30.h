#ifndef BSP_SHT30_H
#define BSP_SHT30_H

#include <stdint.h>

typedef enum
{
    BSP_SHT30_OK = 0,
    BSP_SHT30_NOT_CONNECTED,
    BSP_SHT30_READ_ERROR,
    BSP_SHT30_CRC_ERROR
} bsp_sht30_status_t;

typedef struct
{
    int16_t temperature_x10;   // 摄氏度乘以 10，保留负温度。
    uint16_t humidity_x10;     // 相对湿度乘以 10，范围 0～1000。
} bsp_sht30_sample_t;

#define BSP_SHT30_CONVERSION_MS 20U

// 仅由环境采集任务调用；开始和读取分离，转换期间不占用共享总线。
bsp_sht30_status_t bsp_sht30_start_measurement(void);
bsp_sht30_status_t bsp_sht30_read_measurement(bsp_sht30_sample_t *sample);

#endif

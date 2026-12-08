#include "bsp_sht30.h"
#include "platform_i2c1.h"

static uint8_t sensor_address;

// SHT3x 数据手册：CRC-8 初值 0xFF，多项式 0x31，每两字节独立校验。
static uint8_t sht30_crc(const uint8_t *data)
{
    uint8_t crc = 0xFFU;
    for (unsigned byte = 0; byte < 2U; byte++)
    {
        crc ^= data[byte];
        for (unsigned bit = 0; bit < 8U; bit++)
            crc = (crc & 0x80U) ? (uint8_t)((crc << 1) ^ 0x31U) : (uint8_t)(crc << 1);
    }
    return crc;
}

bsp_sht30_status_t bsp_sht30_start_measurement(void)
{
    // 单次高重复性测量，关闭时钟拉伸，让 EEPROM 可在转换期间访问总线。
    static const uint8_t command[] = {0x24U, 0x00U};
    if (sensor_address != 0U &&
        platform_i2c1_transmit(sensor_address, command, sizeof(command)) == HAL_OK)
        return BSP_SHT30_OK;

    sensor_address = 0U;
    // 支持 ADDR 接地或接高两种模块，重接后下次采集自动发现。
    for (uint8_t address = 0x44U; address <= 0x45U; address++)
    {
        if (platform_i2c1_transmit(address, command, sizeof(command)) == HAL_OK)
        {
            sensor_address = address;
            return BSP_SHT30_OK;
        }
    }
    return BSP_SHT30_NOT_CONNECTED;
}

bsp_sht30_status_t bsp_sht30_read_measurement(bsp_sht30_sample_t *sample)
{
    uint8_t data[6];
    if (sample == NULL || sensor_address == 0U ||
        platform_i2c1_receive(sensor_address, data, sizeof(data)) != HAL_OK)
        return BSP_SHT30_READ_ERROR;
    if (sht30_crc(data) != data[2] || sht30_crc(data + 3) != data[5])
        return BSP_SHT30_CRC_ERROR;

    uint32_t temperature = ((uint32_t)data[0] << 8) | data[1];
    uint32_t humidity = ((uint32_t)data[3] << 8) | data[4];
    // 整数换算保留一位小数，不把原始数据误当摄氏度或百分比。
    sample->temperature_x10 = (int16_t)(-450 + (int32_t)((1750U * temperature + 32767U) / 65535U));
    sample->humidity_x10 = (uint16_t)((1000U * humidity + 32767U) / 65535U);
    // CRC 正确也要检查器件量程，异常数值不能被显示为正常环境读数。
    if (sample->temperature_x10 < -400 || sample->temperature_x10 > 1250 || sample->humidity_x10 > 1000U)
        return BSP_SHT30_READ_ERROR;
    return BSP_SHT30_OK;
}

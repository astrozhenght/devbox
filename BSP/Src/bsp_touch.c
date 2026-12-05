#include "bsp_touch.h"
#include "i2c.h"
#include "stm32h7xx_hal.h"
#include <stdio.h>
#include <string.h>

#define GT911_INT_PORT                  GPIOI        // INT 引脚端口
#define GT911_INT_PIN                   GPIO_PIN_11  // INT 引脚
#define GT911_RST_PORT                  GPIOI        // RST 引脚端口
#define GT911_RST_PIN                   GPIO_PIN_10  // RST 引脚

#define GT911_I2C_RADDR                 0xBB         // I2C初始化地址
#define GT911_I2C_WADDR                 0xBA
#define GT911_CFG_ADDR                  0x8047       // 固件配置信息寄存器和配置起始地址
#define GT911_READ_ADDR                 0x814E       // 触摸信息寄存器
#define GT911_ID_ADDR                   0x8140       // 触摸面板ID寄存器
#define GT911_BUFFER_READY              0x80U
#define GT911_MAX_POINTS                5U
#define GT911_ERROR_HOLD_MS             150U

static bsp_touch_info_t touch_info;     // 触摸信息结构体，存储触摸数据
static uint32_t touch_last_good_tick;

// 内部函数声明
static void bsp_touch_reset(void);
static bsp_status_t bsp_touch_send_register_address(uint16_t addr);
static bsp_status_t bsp_touch_write_register(uint16_t addr, uint8_t value);
static bsp_status_t bsp_touch_write_registers(uint16_t addr, uint8_t cnt, uint8_t *value);
static bsp_status_t bsp_touch_read_registers(uint16_t addr, uint8_t cnt, uint8_t *value);
static void bsp_touch_gpio_init(void);
static void bsp_touch_int_config_output(void);
static void bsp_touch_int_config_input(void);


/*************************************************************************************************************************************
 *    函 数 名:    bsp_touch_reset
 *    入口参数:    无
 *    返 回 值:    无
 *    函数功能:    复位GT911
 *    说    明:    复位GT911，并将芯片的I2C地址配置为0xBA/0xBB
 ************************************************************************************************************************************/
static void bsp_touch_reset(void)
{
    bsp_touch_int_config_output(); // 将INT引脚配置为输出

    // 初始化引脚状态
    HAL_GPIO_WritePin(GT911_INT_PORT, GT911_INT_PIN, GPIO_PIN_RESET); // INT输出低电平
    HAL_GPIO_WritePin(GT911_RST_PORT, GT911_RST_PIN, GPIO_PIN_SET);   // RST输出高电平
    platform_i2c_delay(10000); // 规格书没要求

    // 开始执行复位，RST引脚拉低复位
    // INT引脚保持低电平不变，将器件地址设置为0XBA/0XBB
    HAL_GPIO_WritePin(GT911_RST_PORT, GT911_RST_PIN, GPIO_PIN_RESET); // 拉低复位引脚，此时芯片执行复位
    platform_i2c_delay(150000);                                       // 根据规格书要求延时大于100us
    HAL_GPIO_WritePin(GT911_RST_PORT, GT911_RST_PIN, GPIO_PIN_SET);   // 拉高复位引脚，复位结束
    platform_i2c_delay(350000);    // 根据规格书要求延时大于5ms
    bsp_touch_int_config_input();  // INT引脚转为浮空输入
    platform_i2c_delay(20000);     // 延时
}

/*************************************************************************************************************************************
 *    函 数 名:    bsp_touch_send_register_address
 *    入口参数:    addr - 要操作的寄存器
 *    返 回 值:    BSP_OK       - 操作成功
 *                BSP_ERROR    - 操作失败
 *    函数功能:    GT9XX 写操作
 *    说    明:    对指定的寄存器执行写操作
 ************************************************************************************************************************************/
static bsp_status_t bsp_touch_send_register_address(uint16_t addr)
{
    bsp_status_t status = BSP_ERROR;   // 状态标志位

    platform_i2c_start();  // 启动I2C通信
    if (platform_i2c_write_byte(GT911_I2C_WADDR) == PLATFORM_I2C_ACK) // 写数据指令
    {
        // 写入16位地址
        if (platform_i2c_write_byte((uint8_t)(addr >> 8)) == PLATFORM_I2C_ACK)
        {
            if (platform_i2c_write_byte((uint8_t)(addr)) == PLATFORM_I2C_ACK)
            {
                status = BSP_OK; // 操作成功
            }
        }
    }

    return status;
}

/*************************************************************************************************************************************
 *    函 数 名:    bsp_touch_write_register
 *    入口参数:    addr - 要写入的寄存器
 *                    value - 要写入的数据
 *    返 回 值:    BSP_OK - 操作成功
 *                    BSP_ERROR      - 操作失败
 *    函数功能:    GT9XX 写一字节数据
 *    说    明:    对指定的寄存器写入一字节数据
 ************************************************************************************************************************************/
static bsp_status_t bsp_touch_write_register(uint16_t addr, uint8_t value)
{
    bsp_status_t status = BSP_ERROR;

    if (bsp_touch_send_register_address(addr) == BSP_OK) // 写入要操作的寄存器
    {
        if (platform_i2c_write_byte(value) == PLATFORM_I2C_ACK) // 写数据
        {
            status = BSP_OK;
        }
    }
    platform_i2c_stop(); // 停止通讯

    return status;
}

/*************************************************************************************************************************************
 *    函 数 名:    bsp_touch_write_registers
 *    入口参数:    addr - 要写入的寄存器区域首地址
 *                cnt  - 数据长度
 *                value - 要写入的数据区
 *    返 回 值:    BSP_OK - 操作成功
 *                BSP_ERROR      - 操作失败
 *    函数功能:    GT9XX 写寄存器
 *    说    明:    往芯片的寄存器区写入指定长度的数据
 ************************************************************************************************************************************/
static bsp_status_t bsp_touch_write_registers(uint16_t addr, uint8_t cnt, uint8_t *value)
{
    bsp_status_t status = BSP_OK;

    if (bsp_touch_send_register_address(addr) == BSP_OK) // 写入要操作的寄存器
    {
        for (uint8_t i = 0; i < cnt; i++)
        {
            if (platform_i2c_write_byte(value[i]) != PLATFORM_I2C_ACK) // 写入数据
            {
                status = BSP_ERROR;
                break; // 写入失败，退出循环
            }
        }
    }
    else
    {
        status = BSP_ERROR; // 写入寄存器地址失败
    }
    platform_i2c_stop();

    return status;
}

/*************************************************************************************************************************************
 *    函 数 名:    bsp_touch_read_registers
 *    入口参数:    addr - 要读取的寄存器区域首地址
 *                    cnt  - 数据长度
 *                    value - 要读取的数据区
 *    返 回 值:    BSP_OK - 操作成功
 *                    BSP_ERROR      - 操作失败
 *    函数功能:    GT9XX 读寄存器
 *    说    明:    从芯片的寄存器区读取指定长度的数据
 ************************************************************************************************************************************/
static bsp_status_t bsp_touch_read_registers(uint16_t addr, uint8_t cnt, uint8_t *value)
{
    bsp_status_t status = BSP_ERROR;

    if (bsp_touch_send_register_address(addr) == BSP_OK) // 写入要操作的寄存器
    {
        platform_i2c_start(); // 重新启动I2C通讯
        if (platform_i2c_write_byte(GT911_I2C_RADDR) == PLATFORM_I2C_ACK) // 发送读命令
        {
            for (uint8_t i = 0; i < cnt; i++) // 计数
            {
                if (i == (cnt - 1))
                {
                    value[i] = platform_i2c_read_byte(PLATFORM_I2C_NACK); // 读到最后一个数据时发送 非应答信号
                }
                else
                {
                    value[i] = platform_i2c_read_byte(PLATFORM_I2C_ACK); // 发送应答信号
                }
            }
            status = BSP_OK;
        }
    }
    platform_i2c_stop(); // 停止通信

    return status;
}

static void bsp_touch_gpio_init(void)
{
    GPIO_InitTypeDef gpio_init = {0};

    __HAL_RCC_GPIOI_CLK_ENABLE(); // 初始化时钟

    gpio_init.Mode = GPIO_MODE_OUTPUT_PP;   // 推挽输出
    gpio_init.Pull = GPIO_PULLUP;           // 上拉
    gpio_init.Speed = GPIO_SPEED_FREQ_LOW;  // 速度等级
    gpio_init.Pin = GT911_INT_PIN;          // INT
    HAL_GPIO_Init(GT911_INT_PORT, &gpio_init);
    gpio_init.Pin = GT911_RST_PIN;          // RST
    HAL_GPIO_Init(GT911_RST_PORT, &gpio_init);

    HAL_GPIO_WritePin(GT911_INT_PORT, GT911_INT_PIN, GPIO_PIN_RESET); // INT输出低电平
    HAL_GPIO_WritePin(GT911_RST_PORT, GT911_RST_PIN, GPIO_PIN_SET);   // RST输出高电平
}

/*************************************************************************************************************************************
 *    函 数 名: bsp_touch_init
 *    入口参数: 无
 *    返 回 值: BSP_OK  - 初始化成功
 *            BSP_ERROR      - 错误，未检测到触摸屏
 *    函数功能: 触摸IC初始化，并读取相应信息发送到串口
 *    说    明: 初始化触摸面板
 ************************************************************************************************************************************/
bsp_status_t bsp_touch_init(void)
{
    uint8_t info[11];      // 触摸屏IC信息
    uint8_t version = 0;   // 触摸配置版本

    platform_i2c_init();   // 初始化I2C引脚
    bsp_touch_gpio_init(); // 初始化触摸屏的GPIO口
    bsp_touch_reset();     // 复位触摸IC
    if (bsp_touch_read_registers(GT911_ID_ADDR, 11, info) != BSP_OK) // 读触摸屏IC信息
    {
        return BSP_ERROR;
    }
    if (bsp_touch_read_registers(GT911_CFG_ADDR, 1, &version) != BSP_OK) // 读触摸配置版本
    {
        return BSP_ERROR;
    }

    if (info[0] == '9') // 判断第一个字符是否为 9
    {
        printf("Touch ID: GT%.4s \r\n", info);  // 打印触摸芯片的ID
        printf("Firmware Version: 0X%.4x\r\n", (info[5] << 8) + info[4]);  // 芯片固件版本
        printf("Touch Resolution: %d * %d\r\n", (info[7] << 8) + info[6], (info[9] << 8) + info[8]); // 当前触摸分辨率
        printf("Touch Parameter Configuration Version: 0X%.2x \r\n", version);  // 触摸配置版本
        return BSP_OK; // 初始化成功
    }
    else
    {
        printf("Touch Error\r\n"); // 错误，未检测到触摸屏
        return BSP_ERROR;
    }
}

/*****************************************************************************************
 *    函 数 名: bsp_touch_int_config_output
 *    入口参数: 无
 *    返 回 值: 无
 *    函数功能: 配置I2C的INT脚为输出模式
 *    说    明: 无
 ******************************************************************************************/
static void bsp_touch_int_config_output(void)
{
    GPIO_InitTypeDef gpio_init = {0};

    gpio_init.Mode = GPIO_MODE_OUTPUT_PP;  // 输出模式
    gpio_init.Pull = GPIO_PULLUP;          // 上拉
    gpio_init.Speed = GPIO_SPEED_FREQ_LOW; // 速度等级
    gpio_init.Pin = GT911_INT_PIN;         // 初始化 INT 引脚

    HAL_GPIO_Init(GT911_INT_PORT, &gpio_init);
}

/*****************************************************************************************
 *    函 数 名: bsp_touch_int_config_input
 *    入口参数: 无
 *    返 回 值: 无
 *    函数功能: 配置I2C的INT脚为输入模式
 *    说    明: 无
 ******************************************************************************************/
static void bsp_touch_int_config_input(void)
{
    GPIO_InitTypeDef gpio_init = {0};

    gpio_init.Mode = GPIO_MODE_INPUT;      // 输入模式
    gpio_init.Pull = GPIO_NOPULL;          // 浮空
    gpio_init.Speed = GPIO_SPEED_FREQ_LOW; // 速度等级
    gpio_init.Pin = GT911_INT_PIN;         // 初始化 INT 引脚

    HAL_GPIO_Init(GT911_INT_PORT, &gpio_init);
}

/*************************************************************************************************************************************
 *    函 数 名: bsp_touch_read_data
 *    入口参数: 无
 *    返 回 值: 无
 *    函数功能: 触摸扫描
 *    说    明: 在程序里周期性的调用该函数，用以检测触摸操作，触摸信息存储在 touch_info 结构体
 ************************************************************************************************************************************/
bsp_status_t bsp_touch_read_data(bsp_touch_info_t *info)
{
    uint8_t status;
    uint8_t points[8U * BSP_TOUCH_MAX_POINTS];
    bsp_touch_info_t next = {0};
    if (info == NULL) return BSP_ERROR;
    if (bsp_touch_read_registers(GT911_READ_ADDR, 1, &status) != BSP_OK) goto io_error;

    // Bit7 为零表示没有新帧，不表示松手；不能清除尚未就绪的数据。
    if ((status & GT911_BUFFER_READY) == 0U)
    {
        touch_last_good_tick = HAL_GetTick();
        *info = touch_info;
        return BSP_OK;
    }
    uint8_t count = status & 0x0FU;
    if (count > GT911_MAX_POINTS)
    {
        (void)bsp_touch_write_register(GT911_READ_ADDR, 0);
        goto io_error;
    }
    next.num = count > BSP_TOUCH_MAX_POINTS ? BSP_TOUCH_MAX_POINTS : count;
    if (next.num != 0U)
    {
        if (bsp_touch_read_registers(GT911_READ_ADDR + 1U, 8U * next.num, points) != BSP_OK)
            goto io_error;
        for (unsigned i = 0; i < next.num; i++)
        {
            next.x[i] = ((uint16_t)points[2U + 8U * i] << 8) | points[1U + 8U * i];
            next.y[i] = ((uint16_t)points[4U + 8U * i] << 8) | points[3U + 8U * i];
        }
        next.flag = 1;
    }
    // 完整读取后才确认消费；有效新帧的触点数为零才发布松开。
    if (bsp_touch_write_register(GT911_READ_ADDR, 0) != BSP_OK) goto io_error;
    touch_info = next;
    touch_last_good_tick = HAL_GetTick();
    *info = touch_info;
    return BSP_OK;

io_error:
    // 短暂总线错误不打断长按；持续故障则释放，避免控件永久卡在按下状态。
    if ((uint32_t)(HAL_GetTick() - touch_last_good_tick) >= GT911_ERROR_HOLD_MS)
        memset(&touch_info, 0, sizeof(touch_info));
    *info = touch_info;
    return BSP_ERROR;
}

bool bsp_touch_is_pressed(void)
{
    (void)bsp_touch_read_data(&touch_info);
    return touch_info.flag != 0U;
}

void bsp_touch_get_position(uint16_t *x, uint16_t *y)
{
    *y = touch_info.y[0];    // 获取Y坐标
    *x = touch_info.x[0];    // 获取X坐标
}


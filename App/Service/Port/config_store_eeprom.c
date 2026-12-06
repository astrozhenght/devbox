#include "config_store.h"
#include "bsp_eeprom.h"
#include <string.h>

#define SLOT_SIZE 512U
#define CRC_OFFSET 492U
#define COMMIT_OFFSET 496U
static uint8_t record[SLOT_SIZE];
static uint8_t verify[SLOT_SIZE];
static int active_slot = -1;
static uint32_t sequence;
static bool writable;
static int unknown_slot;
static uint32_t unknown_sequence;
typedef char slot_size_check[(32 + 376 + 84 + 4 + 16 == SLOT_SIZE) ? 1 : -1];

static uint32_t read32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void write32(uint8_t *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(value >> (8U * i));
}
static uint32_t crc32(const uint8_t *p, unsigned size)
{
    uint32_t crc = UINT32_MAX;
    while (size--)
    {
        crc ^= *p++;
        for (unsigned bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320U : 0U);
    }
    return ~crc;
}
static bool zeros(const uint8_t *p, unsigned size)
{
    while (size--) if (*p++ != 0U) return false;
    return true;
}
static bool decode(config_values_t *values)
{
    static const unsigned offsets[] = {32, 65, 130, 226};
    static const unsigned caps[] = {33, 65, 96, 48};
    char *fields[] = {values->ssid, values->password, values->api_key, values->city_id};
    uint32_t crc = crc32(record, CRC_OFFSET);
    unsigned version = record[4];
    unsigned payload = version == 1U ? 242U : 376U;
    if (memcmp(record, "DBCF", 4) || (version != 1U && version != 2U) || record[5] != 0 ||
        record[6] != 32 || record[7] != 0 || record[16] != (payload & 255U) || record[17] != (payload >> 8) ||
        record[18] != 0 || record[19] != 2 || !zeros(record + 24, 8) ||
        !zeros(record + 32U + payload, CRC_OFFSET - 32U - payload) || read32(record + CRC_OFFSET) != crc ||
        memcmp(record + COMMIT_OFFSET, "CMIT", 4) ||
        read32(record + 500) != read32(record + 8) ||
        read32(record + 504) != crc || read32(record + 508) != ~crc) return false;
    memset(values, 0, sizeof(*values));
    values->flags = read32(record + 12);
    for (unsigned i = 0; i < 4; i++)
    {
        unsigned length = record[20 + i];
        if (length >= caps[i] || memchr(record + offsets[i], 0, length) != NULL ||
            !zeros(record + offsets[i] + length, caps[i] - length)) return false;
        memcpy(fields[i], record + offsets[i], length);
    }
    if (version == 2U)
    {
        // 按字节解码，EEPROM 布局不依赖 C 结构体的填充和对齐。
        values->wallpaper.source = record[274];
        values->wallpaper.fit = record[275];
        values->wallpaper.builtin_id = record[276] | ((uint16_t)record[277] << 8);
        unsigned length = record[278] | ((unsigned)record[279] << 8);
        if (length >= sizeof(values->wallpaper.path) || memchr(record + 280, 0, length) ||
            !zeros(record + 280 + length, 128U - length)) return false;
        memcpy(values->wallpaper.path, record + 280, length);
    }
    return config_values_valid(values);
}

config_status_t config_store_load(config_values_t *values)
{
    config_values_t decoded;
    bool blank = true, unknown = false, failed = false;
    active_slot = -1;
    sequence = 0;
    writable = false;
    unknown_slot = -1;
    unknown_sequence = 0;
    memset(values, 0, sizeof(*values));
    if (!bsp_eeprom_init()) return CONFIG_STORAGE_ERROR;
    for (unsigned slot = 0; slot < 2; slot++)
    {
        if (!bsp_eeprom_read(slot * SLOT_SIZE, record, SLOT_SIZE))
        {
            failed = true;
            continue;
        }
        bool erased = true;
        for (unsigned i = 0; i < SLOT_SIZE; i++) if (record[i] != 0xFF) erased = false;
        if (!erased) blank = false;
        if (!memcmp(record, "DBCF", 4) && ((record[4] != 1 && record[4] != 2) || record[5] != 0))
        {
            unknown = true;
            uint32_t next = read32(record + 8);
            if (unknown_slot < 0 || (next != unknown_sequence && next - unknown_sequence < 0x80000000U))
            {
                unknown_slot = slot;
                unknown_sequence = next;
            }
        }
        if (decode(&decoded))
        {
            uint32_t next = read32(record + 8);
            // 无符号差值处理序号回绕，两份记录序号差不会达到半个计数周期。
            if (active_slot < 0 || (next != sequence && next - sequence < 0x80000000U))
            {
                active_slot = slot;
                sequence = next;
                *values = decoded;
            }
        }
    }
    // 总线读取不完整时不能确定最新记录，禁止据此覆盖另一个槽。
    if (failed) return CONFIG_STORAGE_ERROR;
    if (unknown && (active_slot < 0 || unknown_sequence == sequence ||
                   unknown_sequence - sequence < 0x80000000U)) return CONFIG_UNSUPPORTED;
    writable = active_slot >= 0 || blank;
    if (active_slot >= 0) return values->flags ? CONFIG_READY : CONFIG_EMPTY;
    return blank ? CONFIG_EMPTY : CONFIG_CORRUPT;
}

bool config_store_save(const config_values_t *values)
{
    if (!writable || !config_values_valid(values)) return false;
    static const unsigned offsets[] = {32, 65, 130, 226};
    const char *fields[] = {values->ssid, values->password, values->api_key, values->city_id};
    unsigned slot = active_slot == 0 ? 1U : 0U;
    uint16_t base = slot * SLOT_SIZE;
    memset(record, 0, sizeof(record));
    memcpy(record, "DBCF", 4);
    record[4] = 2; record[6] = 32; record[16] = 0x78; record[17] = 1; record[19] = 2;
    write32(record + 8, sequence + 1U);
    write32(record + 12, values->flags);
    for (unsigned i = 0; i < 4; i++)
    {
        unsigned length = strlen(fields[i]);
        record[20 + i] = length;
        memcpy(record + offsets[i], fields[i], length);
    }
    record[274] = values->wallpaper.source;
    record[275] = values->wallpaper.fit;
    record[276] = (uint8_t)values->wallpaper.builtin_id;
    record[277] = (uint8_t)(values->wallpaper.builtin_id >> 8);
    unsigned path_length = strlen(values->wallpaper.path);
    record[278] = (uint8_t)path_length;
    record[279] = (uint8_t)(path_length >> 8);
    memcpy(record + 280, values->wallpaper.path, path_length);
    uint32_t crc = crc32(record, CRC_OFFSET);
    write32(record + CRC_OFFSET, crc);
    memcpy(record + COMMIT_OFFSET, "CMIT", 4);
    write32(record + 500, sequence + 1U);
    write32(record + 504, crc);
    write32(record + 508, ~crc);

    // 必须先作废旧提交页并确认，再覆盖正文；另一槽始终保持有效。
    uint8_t invalid[16] = {0};
    if (!bsp_eeprom_write(base + COMMIT_OFFSET, invalid, sizeof(invalid)) ||
        !bsp_eeprom_read(base + COMMIT_OFFSET, verify, sizeof(invalid)) ||
        memcmp(invalid, verify, sizeof(invalid))) return false;
    if (!bsp_eeprom_write(base, record, COMMIT_OFFSET) ||
        !bsp_eeprom_read(base, verify, COMMIT_OFFSET) ||
        memcmp(record, verify, COMMIT_OFFSET)) return false;
    if (!bsp_eeprom_write(base + COMMIT_OFFSET, record + COMMIT_OFFSET, 16) ||
        !bsp_eeprom_read(base, verify, SLOT_SIZE) || memcmp(record, verify, SLOT_SIZE)) return false;
    active_slot = slot;
    sequence++;
    return true;
}

bool config_store_reset_wallpaper(const config_wallpaper_t *wallpaper)
{
    config_values_t empty = {0};
    if (wallpaper != NULL) empty.wallpaper = *wallpaper;
    // 显式复位仍采用事务提交，已有有效槽在新记录提交前不被破坏。
    if (!bsp_eeprom_init()) return false;
    if (unknown_slot >= 0 && (active_slot < 0 || unknown_sequence == sequence ||
                             unknown_sequence - sequence < 0x80000000U))
    {
        // 已确认恢复默认时，保留未知记录，向另一槽提交更高序号的空配置。
        active_slot = unknown_slot;
        sequence = unknown_sequence;
    }
    writable = true;
    return config_store_save(&empty);
}

bool config_store_reset(void)
{
    return config_store_reset_wallpaper(NULL);
}

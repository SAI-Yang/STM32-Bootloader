/**
 * @file    firmware_info.c
 * @brief   固件信息结构体实现
 * @author  刘赛扬
 * @date    2026-05-11
 */

#include "firmware_info.h"
#include "crc32.h"
#include <stdio.h>

void FirmwareInfo_Init(FirmwareHeader_t *hdr, uint32_t version,
                       const uint8_t *data, uint32_t data_len,
                       uint32_t addr, uint32_t ts)
{
    hdr->magic = FW_HEADER_MAGIC;
    hdr->version = version;
    hdr->crc32 = CRC32_Calculate(data, data_len);
    hdr->firmware_size = data_len;
    hdr->target_addr = addr;
    hdr->timestamp = ts;
    memset(hdr->commit_hash, 0, sizeof(hdr->commit_hash));
    memset(hdr->reserved, 0xFF, sizeof(hdr->reserved));
}

int FirmwareInfo_Validate(const FirmwareHeader_t *hdr)
{
    if (hdr->magic != FW_HEADER_MAGIC) {
        return -1;   /* 魔数无效 */
    }

    if (hdr->firmware_size == 0 || hdr->firmware_size > (32 * 1024)) {
        return -1;   /* 固件大小异常 */
    }

    if (hdr->target_addr != 0x08008000UL &&
        hdr->target_addr != 0x08010000UL) {
        return -1;   /* 目标地址无效 */
    }

    return 0;   /* 有效 */
}

int FirmwareInfo_VerifyCRC(const FirmwareHeader_t *hdr, const uint8_t *data)
{
    uint32_t calc = CRC32_Calculate(data, hdr->firmware_size);
    return (calc == hdr->crc32) ? 0 : -1;
}

int FirmwareInfo_IsUpgradable(uint32_t new_ver, uint32_t old_ver)
{
    /* 主版本号大的可升级；主版本相同则次版本号大的可升级 */
    uint8_t new_major = FW_VERSION_MAJOR(new_ver);
    uint8_t old_major = FW_VERSION_MAJOR(old_ver);

    if (new_major > old_major) return 1;
    if (new_major < old_major) return 0;

    /* 次版本 */
    uint8_t new_minor = FW_VERSION_MINOR(new_ver);
    uint8_t old_minor = FW_VERSION_MINOR(old_ver);

    if (new_minor > old_minor) return 1;
    if (new_minor < old_minor) return 0;

    /* 补丁版本 */
    uint16_t new_patch = FW_VERSION_PATCH(new_ver);
    uint16_t old_patch = FW_VERSION_PATCH(old_ver);

    return (new_patch > old_patch) ? 1 : 0;
}

void FirmwareInfo_VersionToString(uint32_t ver, char *str)
{
    uint8_t major = FW_VERSION_MAJOR(ver);
    uint8_t minor = FW_VERSION_MINOR(ver);
    uint16_t patch = FW_VERSION_PATCH(ver);

    sprintf(str, "%d.%d.%d", major, minor, patch);
}

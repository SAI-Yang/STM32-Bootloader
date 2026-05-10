/**
 * @file    firmware_info.h
 * @brief   固件信息结构体与校验
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 固件头结构（存储在固件文件开头）：
 *   [固件头 64B] + [实际固件数据]
 *
 * Bootloader 通过固件头获取版本、大小、CRC 等信息，
 * 用于校验和双备份管理。
 */

#ifndef __FIRMWARE_INFO_H
#define __FIRMWARE_INFO_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <string.h>

/* 固件头魔数 */
#define FW_HEADER_MAGIC         0x46574D52UL    /* "FWMR" */

/* 固件头大小 */
#define FW_HEADER_SIZE          64

/* 固件信息结构体 (位于固件文件开头，固定 64 字节) */
typedef struct __attribute__((packed)) {
    /* 固定标识 */
    uint32_t    magic;              /* 魔数 0x46574D52 ("FWMR") */
    uint32_t    version;            /* 版本号: 主版本8位|次版本8位|补丁16位 */
    uint32_t    crc32;              /* 固件数据（不含头）CRC32 校验值 */
    uint32_t    firmware_size;      /* 固件数据（不含头）长度（字节） */
    uint32_t    target_addr;        /* 目标写入地址 (APP_A_ADDR / APP_B_ADDR) */
    uint32_t    timestamp;          /* 编译时间戳 (Unix epoch) */
    uint8_t     commit_hash[8];     /* Git commit hash 前 8 字节 (可选) */
    uint8_t     reserved[32];       /* 保留，填充为 0xFF */
} FirmwareHeader_t;

/* ========== 辅助宏 ========== */

/* 版本号编码 */
#define FW_VERSION(major, minor, patch) \
    (((uint32_t)(major) << 24) | ((uint32_t)(minor) << 16) | ((uint32_t)(patch) & 0xFFFF))

/* 版本号解码 */
#define FW_VERSION_MAJOR(ver)   ((uint8_t)((ver) >> 24))
#define FW_VERSION_MINOR(ver)   ((uint8_t)((ver) >> 16))
#define FW_VERSION_PATCH(ver)   ((uint16_t)((ver) & 0xFFFF))

/* ========== 接口 ========== */

/**
 * @brief  初始化固件头
 * @param  hdr      固件头指针
 * @param  version  版本编码
 * @param  data     固件数据
 * @param  data_len 固件数据长度
 * @param  addr     目标地址
 * @param  ts       时间戳
 */
void FirmwareInfo_Init(FirmwareHeader_t *hdr, uint32_t version,
                       const uint8_t *data, uint32_t data_len,
                       uint32_t addr, uint32_t ts);

/**
 * @brief  验证固件头是否有效
 * @param  hdr  固件头指针
 * @retval 0 有效, -1 无效
 */
int FirmwareInfo_Validate(const FirmwareHeader_t *hdr);

/**
 * @brief  验证固件数据 CRC
 * @param  hdr   固件头指针
 * @param  data  固件数据指针
 * @retval 0 CRC 匹配, -1 CRC 不匹配
 */
int FirmwareInfo_VerifyCRC(const FirmwareHeader_t *hdr, const uint8_t *data);

/**
 * @brief  检查版本是否可升级（新版本 > 旧版本）
 * @param  new_ver  新版本
 * @param  old_ver  旧版本
 * @retval 1 可升级, 0 不可升级
 */
int FirmwareInfo_IsUpgradable(uint32_t new_ver, uint32_t old_ver);

/**
 * @brief  版本号转字符串
 * @param  ver   版本编码
 * @param  str   输出缓冲区（至少 16 字节）
 */
void FirmwareInfo_VersionToString(uint32_t ver, char *str);

#ifdef __cplusplus
}
#endif

#endif /* __FIRMWARE_INFO_H */

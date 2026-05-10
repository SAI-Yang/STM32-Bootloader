/**
 * @file    sd_loader.h
 * @brief   SD 卡固件读取驱动 (SPI 模式 + FATFS)
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 通过 SPI 接口读取 SD 卡中的 firmware.bin 文件。
 * 依赖 FATFS 文件系统层。
 *
 * 约定：
 *   - 根目录下存放 firmware.bin 固件文件
 *   - 可选存放 firmware.sig 签名文件（CRC32+版本信息）
 */

#ifndef __SD_LOADER_H
#define __SD_LOADER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "stm32f1xx_hal.h"
#include "ff.h"                 /* FATFS */

/* SD 卡 SPI 引脚 (示例配置，根据实际 PCB 修改) */
#define SD_SPI_HANDLE           hspi1
#define SD_CS_PORT              GPIOA
#define SD_CS_PIN               GPIO_PIN_4

/* 固件文件名 */
#define SD_FW_FILENAME          "firmware.bin"
#define SD_SIG_FILENAME         "firmware.sig"

/* ========== 状态码 ========== */
typedef enum {
    SD_OK               = 0x00,
    SD_ERR_MOUNT        = 0x01,     /* 挂载失败 */
    SD_ERR_OPEN         = 0x02,     /* 文件打开失败 */
    SD_ERR_READ         = 0x03,     /* 读取失败 */
    SD_ERR_SIZE         = 0x04,     /* 文件过大 */
    SD_ERR_NO_FILE      = 0x05,     /* 文件不存在 */
    SD_ERR_CRC          = 0x06,     /* CRC 校验失败 */
    SD_ERR_INIT         = 0x07,     /* SPI/SD 初始化失败 */
} SD_LoaderError_t;

/* ========== 签名文件结构 ========== */
typedef struct __attribute__((packed)) {
    uint32_t crc32;                 /* 固件 CRC32 */
    uint32_t version;               /* 版本号 (0xMMmmPP) */
    uint32_t file_size;             /* 固件大小 */
    uint8_t  reserved[20];
} SD_Signature_t;

/* ========== 接口 ========== */

/**
 * @brief  初始化 SD 卡
 * @return SD_LoaderError_t
 */
SD_LoaderError_t SD_Loader_Init(void);

/**
 * @brief  从 SD 卡读取固件到缓冲区
 * @param  buf     输出缓冲区
 * @param  buf_size 缓冲区大小
 * @param  out_len  实际读取长度
 * @return SD_LoaderError_t
 */
SD_LoaderError_t SD_Loader_ReadFirmware(uint8_t *buf, uint32_t buf_size, uint32_t *out_len);

/**
 * @brief  读取签名文件
 * @param  sig  输出签名结构体
 * @return SD_LoaderError_t
 */
SD_LoaderError_t SD_Loader_ReadSignature(SD_Signature_t *sig);

/**
 * @brief  卸载 SD 卡
 */
void SD_Loader_DeInit(void);

#ifdef __cplusplus
}
#endif

#endif /* __SD_LOADER_H */

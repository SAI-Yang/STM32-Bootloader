/**
 * @file    sd_loader.c
 * @brief   SD 卡固件读取 (SPI + FATFS)
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 通过 SPI 接口驱动 SD 卡，使用 FATFS 文件系统读取 firmware.bin。
 *
 * 硬件配置：
 *   - SPI1: PA5(SCK), PA6(MISO), PA7(MOSI)
 *   - CS:   PA4 (GPIO)
 *   - 时钟: 400kHz (初始化) / 18MHz (正常)
 *
 * 注意：需要 FATFS 源码（ff.c/ff.h）集成到项目中。
 * CubeMX 可以自动生成 FATFS + SPI 驱动。
 */

#include "sd_loader.h"
#include "bootloader.h"
#include <string.h>

/* ========== 静态变量 ========== */
static FATFS sd_fatfs;          /* FATFS 文件系统对象 */
static uint8_t sd_mounted = 0;

/* ========== SPI 引脚控制 ========== */
#define SD_CS_LOW()     HAL_GPIO_WritePin(SD_CS_PORT, SD_CS_PIN, GPIO_PIN_RESET)
#define SD_CS_HIGH()    HAL_GPIO_WritePin(SD_CS_PORT, SD_CS_PIN, GPIO_PIN_SET)

/* ========== SPI 读写字节 ========== */
static uint8_t SD_SPI_ReadWriteByte(uint8_t data)
{
    uint8_t rx;
    HAL_SPI_TransmitReceive(&SD_SPI_HANDLE, &data, &rx, 1, 100);
    return rx;
}

/* ========== 接口实现 ========== */

SD_LoaderError_t SD_Loader_Init(void)
{
    FRESULT fr;

    /* 初始化 CS 引脚 */
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = SD_CS_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(SD_CS_PORT, &GPIO_InitStruct);

    SD_CS_HIGH();

    /* 发送至少 74 个 SPI 时钟脉冲以初始化 SD 卡 */
    SD_CS_HIGH();
    for (int i = 0; i < 10; i++) {
        SD_SPI_ReadWriteByte(0xFF);
    }

    /* 挂载 FATFS */
    fr = f_mount(&sd_fatfs, "", 1);
    if (fr != FR_OK) {
        BL_PRINT("SD 卡挂载失败: %d", fr);
        return SD_ERR_MOUNT;
    }

    sd_mounted = 1;
    BL_PRINT("SD 卡挂载成功");
    return SD_OK;
}

SD_LoaderError_t SD_Loader_ReadFirmware(uint8_t *buf, uint32_t buf_size, uint32_t *out_len)
{
    FIL fil;
    FRESULT fr;
    UINT bytes_read;
    UINT total_read = 0;

    if (!sd_mounted) {
        return SD_ERR_INIT;
    }

    /* 打开固件文件 */
    fr = f_open(&fil, SD_FW_FILENAME, FA_READ);
    if (fr != FR_OK) {
        BL_PRINT("无法打开 %s: %d", SD_FW_FILENAME, fr);
        return (fr == FR_NO_FILE) ? SD_ERR_NO_FILE : SD_ERR_OPEN;
    }

    /* 检查文件大小 */
    if (f_size(&fil) > buf_size) {
        BL_PRINT("固件文件过大: %lu > %lu", f_size(&fil), buf_size);
        f_close(&fil);
        return SD_ERR_SIZE;
    }

    /* 读取文件 */
    fr = f_read(&fil, buf, buf_size, &bytes_read);
    if (fr != FR_OK) {
        BL_PRINT("读取固件文件失败: %d", fr);
        f_close(&fil);
        return SD_ERR_READ;
    }

    total_read += bytes_read;

    /* 如果文件还有剩余继续读 */
    while (bytes_read > 0 && total_read < buf_size) {
        fr = f_read(&fil, buf + total_read, buf_size - total_read, &bytes_read);
        if (fr != FR_OK) {
            f_close(&fil);
            return SD_ERR_READ;
        }
        total_read += bytes_read;
    }

    f_close(&fil);

    *out_len = total_read;
    BL_PRINT("SD 卡固件读取完成: %lu 字节", total_read);
    return SD_OK;
}

SD_LoaderError_t SD_Loader_ReadSignature(SD_Signature_t *sig)
{
    FIL fil;
    FRESULT fr;
    UINT bytes_read;

    if (!sd_mounted) {
        return SD_ERR_INIT;
    }

    fr = f_open(&fil, SD_SIG_FILENAME, FA_READ);
    if (fr != FR_OK) {
        return SD_ERR_NO_FILE;
    }

    fr = f_read(&fil, sig, sizeof(SD_Signature_t), &bytes_read);
    f_close(&fil);

    if (fr != FR_OK || bytes_read != sizeof(SD_Signature_t)) {
        return SD_ERR_READ;
    }

    return SD_OK;
}

void SD_Loader_DeInit(void)
{
    if (sd_mounted) {
        f_mount(NULL, "", 0);
        sd_mounted = 0;
    }
}

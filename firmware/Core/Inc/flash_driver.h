/**
 * @file    flash_driver.h
 * @brief   STM32F103 Flash 读写擦除驱动封装
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 基于 HAL 库的 Flash 操作，提供页擦除、写入（半字/双字）、读取、
 * 批量写入等接口，含完整错误处理。
 */

#ifndef __FLASH_DRIVER_H
#define __FLASH_DRIVER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "stm32f1xx_hal.h"

/* ========== 错误码 ========== */
typedef enum {
    FLASH_OK            = 0x00,
    FLASH_ERR_UNLOCK    = 0x01,     /* 解锁失败 */
    FLASH_ERR_ERASE     = 0x02,     /* 擦除失败 */
    FLASH_ERR_WRITE     = 0x03,     /* 写入失败 */
    FLASH_ERR_ADDR      = 0x04,     /* 地址越界 */
    FLASH_ERR_ALIGN     = 0x05,     /* 对齐错误 */
    FLASH_ERR_TIMEOUT   = 0x06,     /* 超时 */
    FLASH_ERR_PROTECTED = 0x07,     /* 写保护 */
} FlashError_t;

/* ========== 接口函数 ========== */

/**
 * @brief  初始化 Flash 驱动
 * @note   通常为空，保留用于未来扩展
 */
void Flash_Init(void);

/**
 * @brief  擦除指定地址的页
 * @param  addr  页起始地址（必须按页对齐）
 * @return FlashError_t
 */
FlashError_t Flash_ErasePage(uint32_t addr);

/**
 * @brief  擦除指定地址范围内的所有页
 * @param  start_addr  起始地址
 * @param  end_addr    结束地址（不含，即擦除 [start, end)）
 * @return FlashError_t
 */
FlashError_t Flash_EraseRange(uint32_t start_addr, uint32_t end_addr);

/**
 * @brief  写入半字（16 位）
 * @param  addr  写入地址（必须半字对齐）
 * @param  data  半字数据
 * @return FlashError_t
 */
FlashError_t Flash_WriteHalfWord(uint32_t addr, uint16_t data);

/**
 * @brief  写入双字（64 位）
 * @param  addr  写入地址（必须双字对齐）
 * @param  data  双字数据指针
 * @return FlashError_t
 */
FlashError_t Flash_WriteDoubleWord(uint32_t addr, const uint64_t *data);

/**
 * @brief  写入数据块（自动处理对齐）
 * @param  addr  目标地址（必须 32 位对齐）
 * @param  data  源数据指针
 * @param  len   数据长度（字节）
 * @return FlashError_t
 */
FlashError_t Flash_WriteBuffer(uint32_t addr, const uint8_t *data, uint32_t len);

/**
 * @brief  从 Flash 读取数据
 * @param  addr  源地址
 * @param  buf   输出缓冲区
 * @param  len   读取长度（字节）
 */
void Flash_ReadBuffer(uint32_t addr, uint8_t *buf, uint32_t len);

/**
 * @brief  锁定 Flash
 */
void Flash_Lock(void);

/**
 * @brief  验证 Flash 内容与缓冲区是否一致
 * @param  addr  源地址
 * @param  data  对比数据指针
 * @param  len   对比长度
 * @retval 0 一致, >0 不一致（首个差异字节偏移）
 */
int32_t Flash_Verify(uint32_t addr, const uint8_t *data, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif /* __FLASH_DRIVER_H */

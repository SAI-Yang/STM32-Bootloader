/**
 * @file    flash_driver.c
 * @brief   STM32F103 Flash 驱动 — 基于 HAL 库的读写擦除封装
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * STM32F103C8 有 64KB Flash，每页 1KB。
 * 页擦除最小单位 1KB，写入最小单位 16 位（半字）。
 * 写入前必须先擦除。
 */

#include "flash_driver.h"
#include "bootloader.h"

/* ========== 内部辅助 ========== */

/**
 * @brief  检查地址是否在 Flash 范围内
 */
static inline int IsValidAddr(uint32_t addr)
{
    return (addr >= FLASH_BASE_ADDR &&
            addr < (FLASH_BASE_ADDR + FLASH_TOTAL_SIZE));
}

/**
 * @brief  检查地址是否页对齐
 */
static inline int IsPageAligned(uint32_t addr)
{
    return (addr % FLASH_PAGE_SIZE) == 0;
}

/* ========== 接口实现 ========== */

void Flash_Init(void)
{
    /* HAL 库 Flash 初始化为空操作 */
}

FlashError_t Flash_ErasePage(uint32_t addr)
{
    uint32_t page_err;
    HAL_StatusTypeDef hal_status;

    if (!IsValidAddr(addr) || !IsPageAligned(addr)) {
        return FLASH_ERR_ADDR;
    }

    /* 解锁 Flash */
    HAL_FLASH_Unlock();

    /* 擦除指定页 */
    FLASH_EraseInitTypeDef erase_init = {
        .TypeErase = FLASH_TYPEERASE_PAGES,
        .PageAddress = addr,
        .NbPages = 1,
    };

    hal_status = HAL_FLASHEx_Erase(&erase_init, &page_err);
    HAL_FLASH_Lock();

    if (hal_status != HAL_OK) {
        BL_PRINT("Flash 擦除失败 @ 0x%08lX, err=%lu", addr, page_err);
        return FLASH_ERR_ERASE;
    }

    return FLASH_OK;
}

FlashError_t Flash_EraseRange(uint32_t start_addr, uint32_t end_addr)
{
    uint32_t page_err;
    HAL_StatusTypeDef hal_status;

    if (!IsValidAddr(start_addr) || !IsValidAddr(end_addr - 1)) {
        return FLASH_ERR_ADDR;
    }

    /* 起始地址按页对齐 */
    uint32_t aligned_start = start_addr & ~(FLASH_PAGE_SIZE - 1);

    /* 计算需要擦除的页数 */
    uint32_t nb_pages = (end_addr - aligned_start + FLASH_PAGE_SIZE - 1) / FLASH_PAGE_SIZE;

    /* 最多不超过 Flash 总大小 */
    if (aligned_start + nb_pages * FLASH_PAGE_SIZE > FLASH_BASE_ADDR + FLASH_TOTAL_SIZE) {
        return FLASH_ERR_ADDR;
    }

    HAL_FLASH_Unlock();

    FLASH_EraseInitTypeDef erase_init = {
        .TypeErase = FLASH_TYPEERASE_PAGES,
        .PageAddress = aligned_start,
        .NbPages = nb_pages,
    };

    hal_status = HAL_FLASHEx_Erase(&erase_init, &page_err);
    HAL_FLASH_Lock();

    if (hal_status != HAL_OK) {
        BL_PRINT("Flash 批量擦除失败, err=%lu", page_err);
        return FLASH_ERR_ERASE;
    }

    return FLASH_OK;
}

FlashError_t Flash_WriteHalfWord(uint32_t addr, uint16_t data)
{
    HAL_StatusTypeDef hal_status;

    if (!IsValidAddr(addr) || (addr & 0x01)) {
        return FLASH_ERR_ALIGN;
    }

    HAL_FLASH_Unlock();
    hal_status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, addr, data);
    HAL_FLASH_Lock();

    if (hal_status != HAL_OK) {
        return FLASH_ERR_WRITE;
    }

    return FLASH_OK;
}

FlashError_t Flash_WriteDoubleWord(uint32_t addr, const uint64_t *data)
{
    HAL_StatusTypeDef hal_status;

    if (!IsValidAddr(addr) || (addr & 0x07)) {
        return FLASH_ERR_ALIGN;
    }

    HAL_FLASH_Unlock();
    hal_status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr, *data);
    HAL_FLASH_Lock();

    if (hal_status != HAL_OK) {
        return FLASH_ERR_WRITE;
    }

    return FLASH_OK;
}

FlashError_t Flash_WriteBuffer(uint32_t addr, const uint8_t *data, uint32_t len)
{
    FlashError_t err;

    if (!IsValidAddr(addr) || !IsValidAddr(addr + len - 1)) {
        return FLASH_ERR_ADDR;
    }

    /* STM32F103 要求 32 位对齐写入效率最高 */
    HAL_FLASH_Unlock();

    for (uint32_t i = 0; i < len; i += 4) {
        uint32_t word = 0;
        uint32_t remaining = len - i;

        if (remaining >= 4) {
            memcpy(&word, data + i, 4);
        } else {
            /* 最后不足 4 字节：读取原值避免越界，但 STM32 写半字即可 */
            memcpy(&word, data + i, remaining);
            if (remaining == 2) {
                /* 按半字写入 */
                uint16_t half = *(const uint16_t *)(data + i);
                err = Flash_WriteHalfWord(addr + i, half);
                if (err != FLASH_OK) {
                    HAL_FLASH_Lock();
                    return err;
                }
                continue;
            }
            /* remaining == 1: 读回原半字，只改低字节 */
            if (remaining == 1) {
                uint16_t orig;
                Flash_ReadBuffer(addr + i, (uint8_t *)&orig, 2);
                orig = (orig & 0xFF00) | data[i];
                err = Flash_WriteHalfWord(addr + i, orig);
                if (err != FLASH_OK) {
                    HAL_FLASH_Lock();
                    return err;
                }
                continue;
            }
        }

        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + i, word) != HAL_OK) {
            HAL_FLASH_Lock();
            return FLASH_ERR_WRITE;
        }
    }

    HAL_FLASH_Lock();
    return FLASH_OK;
}

void Flash_ReadBuffer(uint32_t addr, uint8_t *buf, uint32_t len)
{
    /* Flash 可以直接在寻址空间内读取 */
    for (uint32_t i = 0; i < len; i++) {
        buf[i] = *(volatile uint8_t *)(addr + i);
    }
}

void Flash_Lock(void)
{
    HAL_FLASH_Lock();
}

int32_t Flash_Verify(uint32_t addr, const uint8_t *data, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        uint8_t flash_byte = *(volatile uint8_t *)(addr + i);
        if (flash_byte != data[i]) {
            return (int32_t)i;
        }
    }
    return 0;   /* 全部一致 */
}

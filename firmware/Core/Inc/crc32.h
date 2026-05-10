/**
 * @file    crc32.h
 * @brief   CRC32 校验 — 标准 IEEE 802.3 查表法
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 多项式: 0x04C11DB7
 * 初始值: 0xFFFFFFFF
 * 结果异或: 0xFFFFFFFF
 */

#ifndef __CRC32_H
#define __CRC32_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/**
 * @brief  计算 CRC32 校验值
 * @param  data  输入数据指针
 * @param  len   数据长度（字节）
 * @return 32 位 CRC 值
 */
uint32_t CRC32_Calculate(const uint8_t *data, uint32_t len);

/**
 * @brief  增量式 CRC32 计算（用于分块传输时累计校验）
 * @param  crc   当前 CRC 值（首次调用传 0xFFFFFFFF）
 * @param  data  数据块指针
 * @param  len   数据块长度
 * @return 更新后的 CRC 值
 */
uint32_t CRC32_Update(uint32_t crc, const uint8_t *data, uint32_t len);

/**
 * @brief  CRC32 终结
 * @param  crc  累计 CRC 值
 * @return 最终 CRC 校验值
 */
uint32_t CRC32_Finalize(uint32_t crc);

#ifdef __cplusplus
}
#endif

#endif /* __CRC32_H */

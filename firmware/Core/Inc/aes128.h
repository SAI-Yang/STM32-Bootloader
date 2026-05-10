/**
 * @file    aes128.h
 * @brief   AES-128 ECB 模式加密/解密
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 基于开源 tiny-AES 库的 C 实现，仅 ECB 模式。
 * 加密时数据长度自动补齐为 16 字节（PKCS7）。
 * 解密后按 PKCS7 去除填充。
 */

#ifndef __AES128_H
#define __AES128_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* AES-128 块大小 */
#define AES_BLOCK_SIZE          16
#define AES_KEY_SIZE            16
#define AES_EXPANDED_KEY_SIZE   176     /* 16 * 11 轮 */

/* ========== 状态码 ========== */
typedef enum {
    AES_OK      = 0,
    AES_ERROR   = 1,
} AES_Status_t;

/**
 * @brief  初始化 AES 上下文（密钥扩展）
 * @param  key  16 字节密钥
 * @param  ctx  输出上下文（含扩展密钥）
 */
void AES128_Init(const uint8_t *key, void *ctx);

/**
 * @brief  AES-128 ECB 加密
 * @param  ctx    AES 上下文
 * @param  plain  明文输入（长度必须为 16 的倍数）
 * @param  cipher 密文输出
 * @param  len    数据长度（字节，必须为 16 的倍数）
 */
void AES128_ECB_Encrypt(void *ctx, const uint8_t *plain, uint8_t *cipher, uint32_t len);

/**
 * @brief  AES-128 ECB 解密
 * @param  ctx    AES 上下文
 * @param  cipher 密文输入
 * @param  plain  明文输出
 * @param  len    数据长度（字节，必须为 16 的倍数）
 */
void AES128_ECB_Decrypt(void *ctx, const uint8_t *cipher, uint8_t *plain, uint32_t len);

/**
 * @brief  加密固件数据（自动 PKCS7 填充）
 * @param  ctx      AES 上下文
 * @param  in       输入明文
 * @param  in_len   输入长度（字节）
 * @param  out      输出密文缓冲区（需要比 in_len 多 16 字节）
 * @param  out_len  输出实际密文长度
 * @return AES_Status_t
 */
AES_Status_t AES128_EncryptBuffer(void *ctx, const uint8_t *in, uint32_t in_len,
                                   uint8_t *out, uint32_t *out_len);

/**
 * @brief  解密固件数据（自动去除 PKCS7 填充）
 * @param  ctx      AES 上下文
 * @param  in       输入密文
 * @param  in_len   输入长度（字节，必须为 16 的倍数）
 * @param  out      输出明文缓冲区
 * @param  out_len  输出实际明文长度
 * @return AES_Status_t
 */
AES_Status_t AES128_DecryptBuffer(void *ctx, const uint8_t *in, uint32_t in_len,
                                   uint8_t *out, uint32_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* __AES128_H */

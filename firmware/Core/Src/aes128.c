/**
 * @file    aes128.c
 * @brief   AES-128 ECB 模式加密/解密
 * @author  刘赛扬 (基于开源 tiny-AES 实现)
 * @date    2026-05-11
 *
 * 实现标准 AES-128 算法：
 *   - 密钥扩展 (Key Expansion)
 *   - SubBytes / ShiftRows / MixColumns
 *   - ECB 模式
 *   - PKCS7 填充
 *
 * 参考: https://github.com/kokke/tiny-AES-c
 */

#include "aes128.h"
#include <string.h>

/* ========== AES S-Box ========== */
static const uint8_t sbox[256] = {
    0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
    0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
    0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
    0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
    0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
    0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
    0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
    0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
    0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
    0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
    0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
    0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
    0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
    0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
    0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
    0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16,
};

static const uint8_t rsbox[256] = {
    0x52, 0x09, 0x6a, 0xd5, 0x30, 0x36, 0xa5, 0x38, 0xbf, 0x40, 0xa3, 0x9e, 0x81, 0xf3, 0xd7, 0xfb,
    0x7c, 0xe3, 0x39, 0x82, 0x9b, 0x2f, 0xff, 0x87, 0x34, 0x8e, 0x43, 0x44, 0xc4, 0xde, 0xe9, 0xcb,
    0x54, 0x7b, 0x94, 0x32, 0xa6, 0xc2, 0x23, 0x3d, 0xee, 0x4c, 0x95, 0x0b, 0x42, 0xfa, 0xc3, 0x4e,
    0x08, 0x2e, 0xa1, 0x66, 0x28, 0xd9, 0x24, 0xb2, 0x76, 0x5b, 0xa2, 0x49, 0x6d, 0x8b, 0xd1, 0x25,
    0x72, 0xf8, 0xf6, 0x64, 0x86, 0x68, 0x98, 0x16, 0xd4, 0xa4, 0x5c, 0xcc, 0x5d, 0x65, 0xb6, 0x92,
    0x6c, 0x70, 0x48, 0x50, 0xfd, 0xed, 0xb9, 0xda, 0x5e, 0x15, 0x46, 0x57, 0xa7, 0x8d, 0x9d, 0x84,
    0x90, 0xd8, 0xab, 0x00, 0x8c, 0xbc, 0xd3, 0x0a, 0xf7, 0xe4, 0x58, 0x05, 0xb8, 0xb3, 0x45, 0x06,
    0xd0, 0x2c, 0x1e, 0x8f, 0xca, 0x3f, 0x0f, 0x02, 0xc1, 0xaf, 0xbd, 0x03, 0x01, 0x13, 0x8a, 0x6b,
    0x3a, 0x91, 0x11, 0x41, 0x4f, 0x67, 0xdc, 0xea, 0x97, 0xf2, 0xcf, 0xce, 0xf0, 0xb4, 0xe6, 0x73,
    0x96, 0xac, 0x74, 0x22, 0xe7, 0xad, 0x35, 0x85, 0xe2, 0xf9, 0x37, 0xe8, 0x1c, 0x75, 0xdf, 0x6e,
    0x47, 0xf1, 0x1a, 0x71, 0x1d, 0x29, 0xc5, 0x89, 0x6f, 0xb7, 0x62, 0x0e, 0xaa, 0x18, 0xbe, 0x1b,
    0xfc, 0x56, 0x3e, 0x4b, 0xc6, 0xd2, 0x79, 0x20, 0x9a, 0xdb, 0xc0, 0xfe, 0x78, 0xcd, 0x5a, 0xf4,
    0x1f, 0xdd, 0xa8, 0x33, 0x88, 0x07, 0xc7, 0x31, 0xb1, 0x12, 0x10, 0x59, 0x27, 0x80, 0xec, 0x5f,
    0x60, 0x51, 0x7f, 0xa9, 0x19, 0xb5, 0x4a, 0x0d, 0x2d, 0xe5, 0x7a, 0x9f, 0x93, 0xc9, 0x9c, 0xef,
    0xa0, 0xe0, 0x3b, 0x4d, 0xae, 0x2a, 0xf5, 0xb0, 0xc8, 0xeb, 0xbb, 0x3c, 0x83, 0x53, 0x99, 0x61,
    0x17, 0x2b, 0x04, 0x7e, 0xba, 0x77, 0xd6, 0x26, 0xe1, 0x69, 0x14, 0x63, 0x55, 0x21, 0x0c, 0x7d,
};

/* 轮常数 */
static const uint8_t Rcon[11] = {
    0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1b, 0x36
};

/* AES 上下文结构体 */
typedef struct {
    uint8_t RoundKey[AES_EXPANDED_KEY_SIZE];
} AES128_Context_t;

/* ========== 内部函数 ========== */

static uint8_t xtime(uint8_t x)
{
    return (uint8_t)((x << 1) ^ (((x >> 7) & 1) * 0x1b));
}

/* 密钥扩展 */
static void KeyExpansion(AES128_Context_t *ctx, const uint8_t *key)
{
    uint32_t i, j, k;
    uint8_t tempa[4];

    /* 前 16 字节 = 原始密钥 */
    for (i = 0; i < AES_KEY_SIZE; i++) {
        ctx->RoundKey[i] = key[i];
    }

    /* 扩展剩余 160 字节 */
    for (i = AES_KEY_SIZE; i < AES_EXPANDED_KEY_SIZE; i += 4) {
        for (j = 0; j < 4; j++) {
            tempa[j] = ctx->RoundKey[i - 4 + j];
        }

        if (i % AES_KEY_SIZE == 0) {
            /* RotWord */
            k = tempa[0];
            tempa[0] = tempa[1];
            tempa[1] = tempa[2];
            tempa[2] = tempa[3];
            tempa[3] = k;
            /* SubWord */
            tempa[0] = sbox[tempa[0]];
            tempa[1] = sbox[tempa[1]];
            tempa[2] = sbox[tempa[2]];
            tempa[3] = sbox[tempa[3]];
            tempa[0] ^= Rcon[i / AES_KEY_SIZE];
        }

        for (j = 0; j < 4; j++) {
            ctx->RoundKey[i + j] = ctx->RoundKey[i - AES_KEY_SIZE + j] ^ tempa[j];
        }
    }
}

/* 添加轮密钥 */
static void AddRoundKey(uint8_t state[4][4], const uint8_t *roundKey, uint8_t round)
{
    for (uint8_t i = 0; i < 4; i++) {
        for (uint8_t j = 0; j < 4; j++) {
            state[j][i] ^= roundKey[(round * 16) + (i * 4) + j];
        }
    }
}

/* SubBytes 变换 */
static void SubBytes(uint8_t state[4][4])
{
    for (uint8_t i = 0; i < 4; i++) {
        for (uint8_t j = 0; j < 4; j++) {
            state[j][i] = sbox[state[j][i]];
        }
    }
}

/* InvSubBytes 变换 */
static void InvSubBytes(uint8_t state[4][4])
{
    for (uint8_t i = 0; i < 4; i++) {
        for (uint8_t j = 0; j < 4; j++) {
            state[j][i] = rsbox[state[j][i]];
        }
    }
}

/* ShiftRows 变换 */
static void ShiftRows(uint8_t state[4][4])
{
    uint8_t temp;
    /* 第 1 行左移 1 */
    temp = state[1][0];
    state[1][0] = state[1][1];
    state[1][1] = state[1][2];
    state[1][2] = state[1][3];
    state[1][3] = temp;
    /* 第 2 行左移 2 */
    temp = state[2][0];
    state[2][0] = state[2][2];
    state[2][2] = temp;
    temp = state[2][1];
    state[2][1] = state[2][3];
    state[2][3] = temp;
    /* 第 3 行左移 3 = 右移 1 */
    temp = state[3][3];
    state[3][3] = state[3][2];
    state[3][2] = state[3][1];
    state[3][1] = state[3][0];
    state[3][0] = temp;
}

/* InvShiftRows 变换 */
static void InvShiftRows(uint8_t state[4][4])
{
    uint8_t temp;
    /* 第 1 行右移 1 */
    temp = state[1][3];
    state[1][3] = state[1][2];
    state[1][2] = state[1][1];
    state[1][1] = state[1][0];
    state[1][0] = temp;
    /* 第 2 行右移 2 */
    temp = state[2][0];
    state[2][0] = state[2][2];
    state[2][2] = temp;
    temp = state[2][1];
    state[2][1] = state[2][3];
    state[2][3] = temp;
    /* 第 3 行右移 3 = 左移 1 */
    temp = state[3][0];
    state[3][0] = state[3][1];
    state[3][1] = state[3][2];
    state[3][2] = state[3][3];
    state[3][3] = temp;
}

/* MixColumns 变换 */
static void MixColumns(uint8_t state[4][4])
{
    for (uint8_t i = 0; i < 4; i++) {
        uint8_t a[4], b[4];
        for (uint8_t j = 0; j < 4; j++) {
            a[j] = state[j][i];
            b[j] = xtime(a[j]);
        }
        state[0][i] = b[0] ^ a[1] ^ b[1] ^ a[2] ^ a[3];
        state[1][i] = a[0] ^ b[1] ^ a[2] ^ b[2] ^ a[3];
        state[2][i] = a[0] ^ a[1] ^ b[2] ^ a[3] ^ b[3];
        state[3][i] = a[0] ^ b[0] ^ a[1] ^ a[2] ^ b[3];
    }
}

/* InvMixColumns 变换 */
static void InvMixColumns(uint8_t state[4][4])
{
    for (uint8_t i = 0; i < 4; i++) {
        uint8_t a[4], c[4], h[4];
        for (uint8_t j = 0; j < 4; j++) {
            a[j] = state[j][i];
            c[j] = xtime(xtime(xtime(a[j] ^ xtime(a[j]))));
            h[j] = xtime(a[j]);
        }
        state[0][i] = c[0] ^ a[1] ^ c[1] ^ a[1] ^ h[1] ^ a[2] ^ c[2] ^ a[3] ^ c[3];
        state[1][i] = a[0] ^ c[0] ^ c[1] ^ a[2] ^ c[2] ^ a[2] ^ h[2] ^ a[3] ^ c[3];
        state[2][i] = a[0] ^ c[0] ^ a[1] ^ c[1] ^ c[2] ^ a[3] ^ c[3] ^ a[3] ^ h[3];
        state[3][i] = a[0] ^ c[0] ^ a[0] ^ h[0] ^ a[1] ^ c[1] ^ a[2] ^ c[2] ^ c[3];
    }
}

/* 加密一个块 */
static void Cipher(uint8_t state[4][4], const AES128_Context_t *ctx)
{
    AddRoundKey(state, ctx->RoundKey, 0);

    for (uint8_t round = 1; round < 10; round++) {
        SubBytes(state);
        ShiftRows(state);
        MixColumns(state);
        AddRoundKey(state, ctx->RoundKey, round);
    }

    SubBytes(state);
    ShiftRows(state);
    AddRoundKey(state, ctx->RoundKey, 10);
}

/* 解密一个块 */
static void InvCipher(uint8_t state[4][4], const AES128_Context_t *ctx)
{
    AddRoundKey(state, ctx->RoundKey, 10);

    for (uint8_t round = 9; round > 0; round--) {
        InvShiftRows(state);
        InvSubBytes(state);
        AddRoundKey(state, ctx->RoundKey, round);
        InvMixColumns(state);
    }

    InvShiftRows(state);
    InvSubBytes(state);
    AddRoundKey(state, ctx->RoundKey, 0);
}

/* ========== API 实现 ========== */

void AES128_Init(const uint8_t *key, void *ctx)
{
    KeyExpansion((AES128_Context_t *)ctx, key);
}

void AES128_ECB_Encrypt(void *ctx, const uint8_t *plain, uint8_t *cipher, uint32_t len)
{
    AES128_Context_t *aes_ctx = (AES128_Context_t *)ctx;

    for (uint32_t offset = 0; offset < len; offset += AES_BLOCK_SIZE) {
        uint8_t state[4][4];
        /* 将输入（列主序）放入 state */
        for (uint8_t i = 0; i < 4; i++) {
            for (uint8_t j = 0; j < 4; j++) {
                state[j][i] = plain[offset + i * 4 + j];
            }
        }

        Cipher(state, aes_ctx);

        /* 从 state 写出 */
        for (uint8_t i = 0; i < 4; i++) {
            for (uint8_t j = 0; j < 4; j++) {
                cipher[offset + i * 4 + j] = state[j][i];
            }
        }
    }
}

void AES128_ECB_Decrypt(void *ctx, const uint8_t *cipher, uint8_t *plain, uint32_t len)
{
    AES128_Context_t *aes_ctx = (AES128_Context_t *)ctx;

    for (uint32_t offset = 0; offset < len; offset += AES_BLOCK_SIZE) {
        uint8_t state[4][4];
        for (uint8_t i = 0; i < 4; i++) {
            for (uint8_t j = 0; j < 4; j++) {
                state[j][i] = cipher[offset + i * 4 + j];
            }
        }

        InvCipher(state, aes_ctx);

        for (uint8_t i = 0; i < 4; i++) {
            for (uint8_t j = 0; j < 4; j++) {
                plain[offset + i * 4 + j] = state[j][i];
            }
        }
    }
}

/* PKCS7 填充 */
static uint8_t PKCS7_Pad(uint8_t *out, const uint8_t *in, uint32_t in_len)
{
    uint32_t block_count = (in_len + AES_BLOCK_SIZE - 1) / AES_BLOCK_SIZE;
    uint32_t padded_len = block_count * AES_BLOCK_SIZE;
    uint8_t pad_val = (uint8_t)(padded_len - in_len);

    memcpy(out, in, in_len);
    for (uint32_t i = in_len; i < padded_len; i++) {
        out[i] = pad_val;
    }

    return (uint8_t)pad_val;
}

/* PKCS7 去填充 */
static uint32_t PKCS7_Unpad(const uint8_t *in, uint32_t in_len)
{
    if (in_len == 0 || in_len % AES_BLOCK_SIZE != 0) return 0;
    uint8_t pad_val = in[in_len - 1];
    if (pad_val > AES_BLOCK_SIZE) return 0;

    for (uint32_t i = in_len - pad_val; i < in_len; i++) {
        if (in[i] != pad_val) return 0;
    }
    return in_len - pad_val;
}

AES_Status_t AES128_EncryptBuffer(void *ctx, const uint8_t *in, uint32_t in_len,
                                   uint8_t *out, uint32_t *out_len)
{
    uint32_t block_count = (in_len + AES_BLOCK_SIZE - 1) / AES_BLOCK_SIZE;
    *out_len = block_count * AES_BLOCK_SIZE;

    uint8_t *padded = out;  /* 使用输出缓冲区的开头部分做填充 */
    (void)PKCS7_Pad(padded, in, in_len);

    AES128_ECB_Encrypt(ctx, padded, out, *out_len);

    return AES_OK;
}

AES_Status_t AES128_DecryptBuffer(void *ctx, const uint8_t *in, uint32_t in_len,
                                   uint8_t *out, uint32_t *out_len)
{
    if (in_len % AES_BLOCK_SIZE != 0) {
        return AES_ERROR;
    }

    AES128_ECB_Decrypt(ctx, in, out, in_len);

    *out_len = PKCS7_Unpad(out, in_len);
    if (*out_len == 0) {
        return AES_ERROR;
    }

    return AES_OK;
}

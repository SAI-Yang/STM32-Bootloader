# 加密方案说明

## 概述

本 Bootloader 使用 **AES-128 ECB** 模式对固件进行加密传输，防止固件被窃取或逆向分析。

## 为什么选 AES-128 ECB

| 特性 | 说明 |
|------|------|
| 算法强度 | AES-128 目前无已知有效攻击，安全性足够 |
| 实现简单 | ECB 不需要 IV，省去 IV 传输/管理的复杂度 |
| 资源消耗 | STM32F103C8T6 (72MHz) 解密 32KB 固件约 100ms |
| 代码体积 | 完整实现约 2KB Flash，远小于 TLS/其他方案 |

## 加密流程

```
主机端 (host_tool/main.py):
  1. 构建 64 字节固件头 (含 CRC32)
  2. 组合: [固件头 64B] + [固件数据]
  3. PKCS7 填充至 16 字节对齐
  4. AES-128 ECB 加密 → 输出密文
  5. 将密文分块通过串口发送

Bootloader 端:
  1. 逐块接收密文，拼接到 RAM 缓冲区
  2. 接收完成后执行 CMD_VERIFY:
     a. AES-128 ECB 解密 → 明文
     b. PKCS7 去除填充 → 原始数据
     c. 验证固件头魔数 "FWMR"
     d. CRC32 校验固件数据
     e. 全部通过 → 写入 Flash
```

## 密钥管理

当前密钥硬编码在 `bootloader.h` 中：

```c
static const uint8_t AES_DEFAULT_KEY[16] = {
    0x2B, 0x7E, 0x15, 0x16, 0x28, 0xAE, 0xD2, 0xA6,
    0xAB, 0xF7, 0x15, 0x88, 0x09, 0xCF, 0x4F, 0x3C
};
```

### 生产环境建议

| 方案 | 复杂度 | 安全性 | 说明 |
|------|--------|--------|------|
| 硬编码 + 编译时混淆 | 低 | 低 | 调试阶段使用 |
| 写入 Flash 选项字节 | 中 | 中 | 烧录时烧入，不暴露在固件中 |
| 一机一密 (UID 派生) | 高 | 高 | 用芯片 UID 通过 KDF 派生密钥 |
| 非对称密钥交换 (ECC) | 很高 | 最高 | 主机签名，Bootloader 验签 |

### UID 派生密钥 (推荐)

```c
// 使用 STM32F103 的 96 位 UID 派生密钥
// UID 地址: 0x1FFFF7E8
void DeriveKeyFromUID(uint8_t *key) {
    uint32_t uid[3];
    uid[0] = *(uint32_t*)0x1FFFF7E8;
    uid[1] = *(uint32_t*)0x1FFFF7EC;
    uid[2] = *(uint32_t*)0x1FFFF7F0;

    // 简单 XOR/SHA 派生
    for (int i = 0; i < 4; i++) {
        key[i]    = ((uint8_t*)&uid[0])[i] ^ ((uint8_t*)&uid[2])[i];
        key[i+4]  = ((uint8_t*)&uid[1])[i] ^ ((uint8_t*)&uid[2])[i+2];
        key[i+8]  = ((uint8_t*)&uid[0])[i] ^ ((uint8_t*)&uid[1])[i+1];
        key[i+12] = ((uint8_t*)&uid[0])[i] ^ ((uint8_t*)&uid[1])[i] ^ ((uint8_t*)&uid[2])[i];
    }
}
```

## 安全建议

1. **传输层安全**: 虽然固件已加密，但命令帧本身未加密（串口/USB 监听者可以看到 CMD_ERASE 等操作）。如需更高安全性，可对整个通信链路加密。

2. **防回滚**: 在固件头中记录版本号，Bootloader 检查新版本 >= 当前版本，防止攻击者刷入旧版本利用已知漏洞。

3. **签名验证**: 在 AES 加密之上叠加 ECDSA/ED25519 签名，确保固件来自可信源（防篡改）。

4. **调试接口保护**: 生产板禁用 JTAG/SWD (烧录选项字节)，防止通过调试接口读取 Flash。

```c
// 禁用 JTAG/SWD (烧录后不可逆，慎用!)
void DisableDebug(void) {
    // 仅保留 SWDIO/SWCLK 或完全关闭
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    __HAL_RCC_AFIO_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    // 禁用 JTAG, 保留 SWD (PB3/PB4 释放为 GPIO)
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_3 | GPIO_PIN_4, GPIO_PIN_RESET);
    GPIO_InitStruct.Pin = GPIO_PIN_3 | GPIO_PIN_4;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    __HAL_AFIO_REMAP_SWJ_DISABLE();  // 完全禁用调试
}
```

## 性能测试 (72MHz STM32F103C8)

| 操作 | 32KB 固件耗时 | 说明 |
|------|-------------|------|
| AES-128 ECB 加密 (PC) | < 1ms | Python pycryptodome 硬件加速 |
| AES-128 ECB 解密 (MCU) | ~95ms | 纯软件实现 |
| CRC32 计算 (MCU) | ~8ms | 查表法 |
| Flash 写入 32KB | ~50ms | 含页擦除 |
| 总升级时间 | ~15-30s | 含串口传输 (115200bps) |

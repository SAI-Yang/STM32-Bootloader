/**
 * @file    bootloader.h
 * @brief   STM32F103C8T6 IAP Bootloader 主头文件
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 定义 Flash 布局、启动标志、加密参数、通信协议等全局宏。
 * ========== Flash 布局 ==========
 * 0x08000000 - Bootloader  (32KB)  [本程序]
 * 0x08008000 - App Slot A  (32KB)  [主固件区]
 * 0x08010000 - App Slot B  (32KB)  [备份固件区]
 * 0x08018000 - Config区    (4KB)   [启动标志、固件信息]
 * 0x08019000 - 剩余 Flash  (28KB)  [预留]
 * ================================
 */

#ifndef __BOOTLOADER_H
#define __BOOTLOADER_H

#ifdef __cplusplus
extern "C" {
#endif

/* ========== Includes ========== */
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "stm32f1xx_hal.h"

/* ========== Flash 地址 ========== */
#define FLASH_BASE_ADDR             0x08000000UL
#define FLASH_PAGE_SIZE             1024UL          /* STM32F103C8 每页 1KB */
#define FLASH_TOTAL_SIZE            (64 * 1024UL)   /* 64KB */

/* Bootloader 区 */
#define BL_ADDR                     0x08000000UL
#define BL_SIZE                     (32 * 1024UL)

/* App Slot A (主固件) */
#define APP_A_ADDR                  0x08008000UL
#define APP_A_SIZE                  (32 * 1024UL)
#define APP_A_PAGES                 (APP_A_SIZE / FLASH_PAGE_SIZE)

/* App Slot B (备份固件) */
#define APP_B_ADDR                  0x08010000UL
#define APP_B_SIZE                  (32 * 1024UL)
#define APP_B_PAGES                 (APP_B_SIZE / FLASH_PAGE_SIZE)

/* Config 区 — 存放启动标志与固件元信息 */
#define CONFIG_ADDR                 0x08018000UL
#define CONFIG_SIZE                 4096UL          /* 4KB */
#define CONFIG_PAGES                (CONFIG_SIZE / FLASH_PAGE_SIZE)

/* 剩余 Flash (用户数据区) */
#define USER_DATA_ADDR              0x08019000UL
#define USER_DATA_SIZE              (28 * 1024UL)

/* ========== 启动标志 ========== */
/* 存储在 CONFIG 区起始位置 */
#define BOOT_MAGIC                  0xA5A5A5A5UL    /* 有效启动标志 */

typedef enum {
    BOOT_REASON_NORMAL      = 0x00,     /* 正常上电/复位 */
    BOOT_REASON_UPDATE_REQ  = 0x01,     /* 请求升级（APP 设置标志后复位） */
    BOOT_REASON_FORCE_BL    = 0x02,     /* 强制进入 Bootloader（GPIO 检测） */
} BootReason_t;

/* Config 区数据结构 (4KB，仅使用前 256B，其余保留) */
typedef struct __attribute__((packed)) {
    uint32_t    magic;                  /* 有效标志 BOOT_MAGIC */
    BootReason_t boot_reason;           /* 启动原因 */
    uint32_t    app_a_valid;            /* App A 有效标志 (0=无效, 1=有效) */
    uint32_t    app_b_valid;            /* App B 有效标志 */
    uint32_t    boot_count;             /* 启动次数计数 */
    uint32_t    update_retry_count;     /* 升级重试次数 */
    uint32_t    reserved[56];           /* 保留 224 字节 */
} BootConfig_t;

/* ========== 加密参数 ========== */
/* AES-128 密钥（16 字节），实际使用请修改！ */
#define AES_KEY_LEN                 16
static const uint8_t AES_DEFAULT_KEY[AES_KEY_LEN] = {
    0x2B, 0x7E, 0x15, 0x16, 0x28, 0xAE, 0xD2, 0xA6,
    0xAB, 0xF7, 0x15, 0x88, 0x09, 0xCF, 0x4F, 0x3C
};

/* ========== 通信协议 ========== */
#define PKG_HEADER_LEN              4
#define PKG_MAX_DATA_LEN            1024
#define PKG_CRC_LEN                 4

/* 帧结构: HEADER(4B) + DATA(N) + CRC32(4B) */
/* HEADER: 0xAA 0x55 CMD LEN */

#define FRAME_SYNC0                 0xAA
#define FRAME_SYNC1                 0x55

/* 命令码 */
#define CMD_NOP                     0x00    /* 空操作 */
#define CMD_GET_INFO                0x01    /* 获取 Bootloader 信息 */
#define CMD_ERASE_FLASH             0x10    /* 擦除 Flash */
#define CMD_WRITE_DATA              0x11    /* 写入数据 */
#define CMD_VERIFY                  0x12    /* 校验固件 */
#define CMD_JUMP_TO_APP             0x20    /* 跳转到 APP */
#define CMD_SWITCH_SLOT             0x21    /* 切换启动槽位 */
#define CMD_GET_VERSION             0x30    /* 获取版本号 */

/* 响应码 */
#define RESP_OK                     0x00
#define RESP_ERROR                  0x01
#define RESP_CRC_ERROR              0x02
#define RESP_ADDR_ERROR             0x03
#define RESP_BUSY                   0x04

/* ========== 超时定义 ========== */
#define BL_TIMEOUT_MS               5000UL
#define FLASH_TIMEOUT_MS            100UL
#define USART_RX_TIMEOUT_MS         3000UL

/* ========== 固件版本 ========== */
#define FW_VERSION_MAJOR            1
#define FW_VERSION_MINOR            0
#define FW_VERSION_PATCH            0

/* ========== 调试输出开关 ========== */
#ifdef BL_DEBUG
    #define BL_PRINT(fmt, ...)  printf("[BL] " fmt "\r\n", ##__VA_ARGS__)
#else
    #define BL_PRINT(fmt, ...)  do {} while(0)
#endif

#ifdef __cplusplus
}
#endif

#endif /* __BOOTLOADER_H */

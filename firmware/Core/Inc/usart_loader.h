/**
 * @file    usart_loader.h
 * @brief   串口固件接收协议层 (USART1)
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 实现帧同步+命令解析的二进制协议。
 * 帧结构: [SYNC0][SYNC1][CMD][LEN][DATA...][CRC32]
 * 与 USB-CDC 共用上层回调接口。
 *
 * 波特率: 115200-8-N-1
 */

#ifndef __USART_LOADER_H
#define __USART_LOADER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "stm32f1xx_hal.h"

/* 接收缓冲区大小 */
#define USART_RX_BUF_SIZE       2048
#define USART_TX_BUF_SIZE       256

/* ========== 协议帧 ========== */
typedef struct __attribute__((packed)) {
    uint8_t  sync0;             /* 0xAA */
    uint8_t  sync1;             /* 0x55 */
    uint8_t  cmd;               /* 命令码 */
    uint16_t len;               /* 数据长度 */
    /* 紧接着是 DATA[len] + CRC32(4B) */
} ProtocolFrame_t;

/* ========== 接收状态机 ========== */
typedef enum {
    USART_RX_IDLE,              /* 等待 SYNC0 */
    USART_RX_SYNC1,             /* 已收到 SYNC0 */
    USART_RX_HEADER,            /* 已收到 SYNC1 */
    USART_RX_DATA,              /* 正在接收数据 */
    USART_RX_CRC,               /* 正在接收 CRC */
    USART_RX_DONE,              /* 一帧完成 */
} USART_RxState_t;

/* ========== 解析回调 ========== */
typedef void (*USART_CmdCallback_t)(uint8_t cmd, const uint8_t *data, uint16_t len);

/* ========== 接口 ========== */

/**
 * @brief  初始化 USART 加载器
 * @param  huart    HAL UART 句柄
 * @param  callback 命令回调
 */
void USART_Loader_Init(UART_HandleTypeDef *huart, USART_CmdCallback_t callback);

/**
 * @brief  启动接收（开启中断/DMA）
 */
void USART_Loader_Start(void);

/**
 * @brief  处理接收数据（在 HAL_UART_RxCpltCallback 中调用）
 * @param  data  接收到的字节
 */
void USART_Loader_ProcessByte(uint8_t data);

/**
 * @brief  发送响应帧
 * @param  cmd     响应对应的命令码
 * @param  status  状态码
 * @param  data    附加数据
 * @param  len     附加数据长度
 */
void USART_Loader_SendResponse(uint8_t cmd, uint8_t status, const uint8_t *data, uint16_t len);

/**
 * @brief  发送原始数据
 * @param  data  数据
 * @param  len   长度
 */
void USART_Loader_SendRaw(const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* __USART_LOADER_H */

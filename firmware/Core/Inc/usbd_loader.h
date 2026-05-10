/**
 * @file    usbd_loader.h
 * @brief   USB-CDC 虚拟串口固件接收驱动
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 基于 STM32 USB 设备库的 CDC 类实现。
 * 与 USART 加载器共用相同的上层协议解析回调，
 * 做到传输方式透明。
 *
 * 用法：
 *   1. USBD_Loader_Init(&hUsbDeviceFS, cmd_callback);
 *   2. USBD_Loader_Start();
 *   3. 在 USBD_CDC_ReceiveCallback 中调用 USBD_Loader_ProcessData()
 */

#ifndef __USBD_LOADER_H
#define __USBD_LOADER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "usbd_cdc_if.h"

/* USB-CDC 接收缓冲区大小 */
#define USBD_RX_BUF_SIZE        2048

/* ========== 接口 ========== */

/**
 * @brief  初始化 USB-CDC 加载器
 * @param  callback 命令回调（与 USART 共用协议解析）
 */
void USBD_Loader_Init(void (*callback)(uint8_t cmd, const uint8_t *data, uint16_t len));

/**
 * @brief  启动 USB-CDC
 */
void USBD_Loader_Start(void);

/**
 * @brief  处理 USB 接收数据（在 CDC_Receive_FS 中调用）
 * @param  Buf   数据缓冲区
 * @param  Len   数据长度
 */
void USBD_Loader_ProcessData(uint8_t *Buf, uint32_t Len);

/**
 * @brief  通过 USB-CDC 发送数据
 * @param  data  数据
 * @param  len   长度
 */
void USBD_Loader_Send(const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* __USBD_LOADER_H */

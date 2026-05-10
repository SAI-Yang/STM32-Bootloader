/**
 * @file    usart_loader.c
 * @brief   串口固件接收协议实现 (USART1)
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 自定义二进制协议：
 *   主机 → Bootloader: [SYNC0][SYNC1][CMD][LEN_L][LEN_H][DATA...][CRC32]
 *   Bootloader → 主机: [SYNC0][SYNC1][CMD][STATUS][LEN_L][LEN_H][DATA...][CRC32]
 *
 * 接收使用状态机 + 字节逐次处理，兼容中断和 DMA 两种模式。
 */

#include "usart_loader.h"
#include "crc32.h"
#include "bootloader.h"

/* ========== 静态变量 ========== */
static UART_HandleTypeDef *usart_handle = NULL;
static USART_CmdCallback_t cmd_callback = NULL;

/* 接收状态机 */
static volatile USART_RxState_t rx_state = USART_RX_IDLE;
static volatile uint8_t rx_header[4];           /* sync0, sync1, cmd, len_lo */
static volatile uint16_t rx_len;                /* 数据长度 */
static volatile uint32_t rx_index;
static uint8_t rx_buffer[USART_RX_BUF_SIZE];
static uint32_t rx_crc;

/* 发送缓冲区 */
static uint8_t tx_buffer[USART_TX_BUF_SIZE];

/* ========== 内部辅助 ========== */

/* 发送一帧（完整） */
static void SendFrame(uint8_t cmd, uint8_t status, const uint8_t *data, uint16_t len)
{
    uint8_t *p = tx_buffer;
    uint32_t frame_len;

    *p++ = FRAME_SYNC0;
    *p++ = FRAME_SYNC1;
    *p++ = cmd;
    *p++ = status;
    *p++ = (uint8_t)(len & 0xFF);
    *p++ = (uint8_t)((len >> 8) & 0xFF);

    if (data && len > 0) {
        memcpy(p, data, len);
        p += len;
    }

    /* 计算 CRC (从 CMD 字段开始到数据结束) */
    uint32_t crc = CRC32_Calculate(tx_buffer + 2, (uint32_t)(p - tx_buffer - 2));

    /* 追加 CRC */
    *p++ = (uint8_t)(crc & 0xFF);
    *p++ = (uint8_t)((crc >> 8) & 0xFF);
    *p++ = (uint8_t)((crc >> 16) & 0xFF);
    *p++ = (uint8_t)((crc >> 24) & 0xFF);

    frame_len = (uint32_t)(p - tx_buffer);

    HAL_UART_Transmit(usart_handle, tx_buffer, frame_len, BL_TIMEOUT_MS);
}

/* ========== 接口实现 ========== */

void USART_Loader_Init(UART_HandleTypeDef *huart, USART_CmdCallback_t callback)
{
    usart_handle = huart;
    cmd_callback = callback;
    rx_state = USART_RX_IDLE;
    rx_index = 0;
}

void USART_Loader_Start(void)
{
    /* 使能 USART 接收中断 */
    __HAL_UART_ENABLE_IT(usart_handle, UART_IT_RXNE);
}

void USART_Loader_ProcessByte(uint8_t data)
{
    switch (rx_state) {
    case USART_RX_IDLE:
        if (data == FRAME_SYNC0) {
            rx_state = USART_RX_SYNC1;
            rx_header[0] = data;
        }
        break;

    case USART_RX_SYNC1:
        if (data == FRAME_SYNC1) {
            rx_state = USART_RX_HEADER;
            rx_header[1] = data;
            rx_index = 2;
        } else if (data == FRAME_SYNC0) {
            /* 双 sync0 是重同步 */
            rx_header[0] = data;
        } else {
            rx_state = USART_RX_IDLE;
        }
        break;

    case USART_RX_HEADER:
        rx_header[rx_index++] = data;
        if (rx_index >= 4) {
            /* header: sync0, sync1, cmd, len_lo */
            rx_len = rx_header[3];                     /* 低 8 位 */
            rx_state = USART_RX_DATA;
            rx_index = 0;

            if (rx_len > 0) {
                if (rx_len > USART_RX_BUF_SIZE) {
                    rx_len = USART_RX_BUF_SIZE;
                }
            } else {
                /* 无数据，直接进入 CRC 阶段 */
                rx_state = USART_RX_CRC;
                rx_index = 0;
            }
        }
        break;

    case USART_RX_DATA:
        rx_buffer[rx_index++] = data;
        if (rx_index >= rx_len) {
            rx_state = USART_RX_CRC;
            rx_index = 0;
        }
        break;

    case USART_RX_CRC:
        ((uint8_t *)&rx_crc)[rx_index++] = data;
        if (rx_index >= 4) {
            rx_state = USART_RX_DONE;

            /* 验证 CRC */
            uint32_t calc_crc = CRC32_Calculate(
                (uint8_t *)&rx_header[2],  /* 从 CMD 开始 */
                2 + rx_len                 /* CMD(1) + LEN(1) + DATA */
            );

            if (calc_crc == rx_crc) {
                /* CRC 正确，调用回调 */
                if (cmd_callback) {
                    cmd_callback(rx_header[2], rx_buffer, rx_len);
                }
            } else {
                /* CRC 错误，发送错误响应 */
                SendFrame(rx_header[2], RESP_CRC_ERROR, NULL, 0);
            }

            rx_state = USART_RX_IDLE;
            rx_index = 0;
        }
        break;

    case USART_RX_DONE:
    default:
        rx_state = USART_RX_IDLE;
        rx_index = 0;
        break;
    }
}

void USART_Loader_SendResponse(uint8_t cmd, uint8_t status, const uint8_t *data, uint16_t len)
{
    SendFrame(cmd, status, data, len);
}

void USART_Loader_SendRaw(const uint8_t *data, uint16_t len)
{
    HAL_UART_Transmit(usart_handle, (uint8_t *)data, len, BL_TIMEOUT_MS);
}

/* ========== USART 中断回调 ========== */
void USART1_IRQHandler(void)
{
    if (__HAL_UART_GET_FLAG(usart_handle, UART_FLAG_RXNE)) {
        uint8_t data = (uint8_t)(usart_handle->Instance->DR & 0xFF);
        USART_Loader_ProcessByte(data);
        __HAL_UART_CLEAR_FLAG(usart_handle, UART_FLAG_RXNE);
    }
}

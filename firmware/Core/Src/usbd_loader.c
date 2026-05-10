/**
 * @file    usbd_loader.c
 * @brief   USB-CDC 虚拟串口固件接收
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 封装 USB CDC 接收，与 USART 加载器共用上层协议解析。
 * 数据经过 usart_loader.c 的 USART_Loader_ProcessByte 逐字节处理，
 * 从而实现代码复用。
 *
 * 注意：需要 STM32 USB 设备库配合使用：
 *   - usbd_conf.c / usbd_desc.c / usbd_cdc_if.c / usbd_cdc.c
 *   - 本文件仅提供集成层
 */

#include "usbd_loader.h"
#include "usart_loader.h"
#include "bootloader.h"
#include <string.h>

/* ========== 静态变量 ========== */
static void (*usbd_cmd_callback)(uint8_t cmd, const uint8_t *data, uint16_t len) = NULL;

/* ========== 接口实现 ========== */

void USBD_Loader_Init(void (*callback)(uint8_t cmd, const uint8_t *data, uint16_t len))
{
    usbd_cmd_callback = callback;
}

void USBD_Loader_Start(void)
{
    /* USB 设备库初始化在 usbd_conf.c 中完成 */
    /* 启动 CDC 接收 */
    USBD_CDC_ReceivePacket(&hUsbDeviceFS);
}

void USBD_Loader_ProcessData(uint8_t *Buf, uint32_t Len)
{
    /**
     * 将 USB 接收到的数据逐字节送入 USART 加载器的状态机。
     *
     * 因为协议解析逻辑相同，我们复用 usart_loader.c 内部的
     * 命令回调分发机制。在 usart_loader.h 中，USART_Loader_ProcessByte
     * 处理完一帧后调用 cmd_callback，我们只需将 usbd_cmd_callback
     * 透传回同一个 OnCommandReceived 即可。
     *
     * 但这里有一个简化方案：直接调用 USART_Loader_ProcessByte。
     * 需要注意的是，usart_loader 内部维护独立的状态机，
     * USB 和 USART 共享同一状态机会导致冲突（多路复用问题）。
     *
     * 实际产品中需要：
     *   方案 A: 为 USB 维护独立的状态机
     *   方案 B: 同时只使用一种传输方式
     *
     * 本实现采用方案 B：Bootloader 中根据检测顺序决定使用哪个接口，
     * 同一时间只有一个活跃的 loader。
     */
    for (uint32_t i = 0; i < Len; i++) {
        USART_Loader_ProcessByte(Buf[i]);
    }

    /* 继续接收 */
    USBD_CDC_ReceivePacket(&hUsbDeviceFS);
}

void USBD_Loader_Send(const uint8_t *data, uint16_t len)
{
    CDC_Transmit_FS((uint8_t *)data, len);
}

/* ========== 注意 ========== */
/**
 * 在实际项目中，需要:
 *
 * 1. 在 usbd_cdc_if.c 中：
 *    - 在 CDC_Receive_FS 函数中调用 USBD_Loader_ProcessData()
 *    - 实现 CDC_Control_FS / CDC_LineCoding 等回调
 *
 * 2. 在 main.c 的 USB 初始化部分：
 *    USBD_Init(&hUsbDeviceFS, &CDC_Desc, 0);
 *    USBD_RegisterClass(&hUsbDeviceFS, &USBD_CDC);
 *    USBD_CDC_RegisterInterface(&hUsbDeviceFS, &USBD_Interface_fops_FS);
 *    USBD_Start(&hUsbDeviceFS);
 *
 * 3. 在 CubeMX 中使能 USB 外设并生成代码。
 *
 * 为保持项目独立可编译，以上代码未包含完整的 USB 设备库文件。
 * 请使用 CubeMX 生成 USB CDC 基础代码后，再集成本文件。
 */

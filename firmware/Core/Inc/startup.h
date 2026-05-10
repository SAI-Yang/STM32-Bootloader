/**
 * @file    startup.h
 * @brief   启动跳转 — Bootloader 跳转到 APP 的核心逻辑
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 跳转流程（标准 ARM Cortex-M3 步骤）：
 *   1. 关闭全局中断 (__disable_irq)
 *   2. 关闭所有外设时钟
 *   3. 复位外设到默认状态
 *   4. 设置主栈指针 (MSP) 为 APP 向量表首个 word
 *   5. 设置系统向量表偏移 (SCB->VTOR)
 *   6. 读取 APP 复位向量并跳转
 *
 * 关键约束：
 *   - 跳转前必须失能所有中断源，否则 APP 可能收到残留中断
 *   - 必须确保 APP 已经正确设置 VECT_TAB_OFFSET
 *   - 跳转后不会返回
 */

#ifndef __STARTUP_H
#define __STARTUP_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "stm32f1xx_hal.h"

/* ========== 接口 ========== */

/**
 * @brief  跳转到 APP 执行
 * @param  app_addr  APP 起始地址（如 0x08008000）
 * @note   此函数不会返回
 */
void JumpToApp(uint32_t app_addr);

/**
 * @brief  验证 APP 向量表有效性
 * @param  app_addr  APP 起始地址
 * @retval 1 有效, 0 无效
 *
 * 检查栈指针是否在 SRAM 范围内，复位向量是否在 Flash 范围内。
 */
int IsValidApp(uint32_t app_addr);

#ifdef __cplusplus
}
#endif

#endif /* __STARTUP_H */

/**
 * @file    startup.c
 * @brief   Bootloader → APP 跳转逻辑
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 跳转流程（关键）：
 *   1. 检查 APP 向量表有效性（栈指针 + 复位向量范围检查）
 *   2. 关闭全局中断
 *   3. 失能所有外设时钟
 *   4. 复位所有外设到默认状态
 *   5. 清理外设中断标志
 *   6. 设置主栈指针 (MSP) = APP 向量表[0]
 *   7. 设置系统向量表偏移 (SCB->VTOR)
 *   8. 跳转到 APP 复位向量 (APP 向量表[1])
 *
 * 注意：
 *   - 跳转前必须确保没有 pending 的中断，否则 APP 收到残留中断会异常
 *   - APP 需要在 startup_stm32f103.s 或编译选项中设置 VECT_TAB_OFFSET
 *   - 跳转后不会返回
 */

#include "startup.h"
#include "bootloader.h"

/**
 * @brief  跳转到 APP
 *
 * 定义函数指针类型：
 *   pFunction：void (*)(void)
 *   APP 的复位向量指向 Reset_Handler
 */
typedef void (*pFunction)(void);

void JumpToApp(uint32_t app_addr)
{
    pFunction JumpToApplication;
    uint32_t stack_ptr;
    uint32_t reset_vector;

    BL_PRINT("准备跳转到 APP @ 0x%08lX", app_addr);

    /* ========== 1. 验证 APP 有效性 ========== */
    if (!IsValidApp(app_addr)) {
        BL_PRINT("APP 无效，无法跳转!");
        return;
    }

    /* ========== 2. 关闭全局中断 ========== */
    __disable_irq();

    /* ========== 3. 失能 SysTick 中断 ========== */
    SysTick->CTRL = 0;
    HAL_SuspendTick();

    /* ========== 4. 失能所有外设时钟 ========== */
    RCC->AHBENR = 0;
    RCC->APB1ENR = 0;
    RCC->APB2ENR = 0;

    /* ========== 5. 复位外设 ========== */
    /* 复位所有外设（RCC 复位寄存器） */
    RCC->APB1RSTR = 0xFFFFFFFF;
    RCC->APB1RSTR = 0;
    RCC->APB2RSTR = 0xFFFFFFFF;
    RCC->APB2RSTR = 0;

    /* ========== 6. 清除所有中断 pending 标志 ========== */
    /* NVIC */
    for (uint32_t i = 0; i < 8; i++) {
        NVIC->ICER[i] = 0xFFFFFFFF;   /* 失能所有中断 */
        NVIC->ICPR[i] = 0xFFFFFFFF;   /* 清除所有 pending */
    }

    /* ========== 7. 读取 APP 向量表 ========== */
    stack_ptr    = *(volatile uint32_t *)app_addr;
    reset_vector = *(volatile uint32_t *)(app_addr + 4);

    BL_PRINT("MSP: 0x%08lX, ResetVector: 0x%08lX", stack_ptr, reset_vector);

    /* ========== 8. 设置系统向量表偏移 (VTOR) ========== */
    SCB->VTOR = app_addr;

    /* ========== 9. 设置主栈指针 ========== */
    __set_MSP(stack_ptr);

    /* ========== 10. 跳转到 APP ========== */
    JumpToApplication = (pFunction)reset_vector;
    JumpToApplication();

    /* 不应该执行到这里 */
    BL_PRINT("跳转失败!");
    while (1);
}

int IsValidApp(uint32_t app_addr)
{
    uint32_t stack_ptr;
    uint32_t reset_vector;

    /* 地址需要页对齐 */
    if (app_addr % FLASH_PAGE_SIZE != 0) {
        return 0;
    }

    /* 读取向量表 */
    stack_ptr    = *(volatile uint32_t *)app_addr;
    reset_vector = *(volatile uint32_t *)(app_addr + 4);

    /**
     * 有效性检查：
     *   - 栈指针必须在 SRAM 范围内 (STM32F103C8: 0x20000000 - 0x20005000)
     *   - 复位向量必须在 Flash 范围内
     */
    if (stack_ptr < 0x20000000 || stack_ptr > 0x20005000) {
        BL_PRINT("APP 栈指针范围异常: 0x%08lX", stack_ptr);
        return 0;
    }

    if (reset_vector < 0x08000000 || reset_vector > 0x0801FFFF) {
        BL_PRINT("APP 复位向量范围异常: 0x%08lX", reset_vector);
        return 0;
    }

    /* 检查 Flash 的前几个 word 不是全 0 或全 1（Flash 擦除后的状态） */
    for (uint32_t i = 0; i < 8; i++) {
        uint32_t word = *(volatile uint32_t *)(app_addr + i * 4);
        if (word != 0xFFFFFFFF && word != 0x00000000) {
            return 1;   /* 至少有一个非空/非擦除态，认为有效 */
        }
    }

    return 0;   /* 全 0 或全 1，判定为无效 */
}

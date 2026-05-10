/**
 * @file    main.c
 * @brief   IAP Bootloader 测试 APP — LED 闪烁 + 串口输出
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * 编译说明：
 *   1. 修改链接脚本 Flash 起始地址为 0x08008000
 *   2. 在编译选项中添加 VECT_TAB_OFFSET=0x8000
 *      (或在 system_stm32f1xx.c 中设置 VECT_TAB_OFFSET)
 *   3. 编译后生成 .bin 文件，用 host_tool 加密发送
 *
 * 行为：
 *   - PA1 LED 每秒闪烁
 *   - USART1 每秒输出 "Hello from APP! v1.0.0"
 *   - 检测到 PC13 按键按下 → 设置升级标志 → 复位进入 Bootloader
 */

#include "stm32f1xx_hal.h"
#include <stdio.h>
#include <string.h>

/* ========== 固件版本 ========== */
#define APP_VERSION_MAJOR   1
#define APP_VERSION_MINOR   0
#define APP_VERSION_PATCH   0

/* ========== 全局句柄 ========== */
static UART_HandleTypeDef huart1;

/* ========== 系统时钟配置 (72MHz) ========== */
static void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    RCC_OscInitStruct.HSEState = RCC_HSE_ON;
    RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
    HAL_RCC_OscConfig(&RCC_OscInitStruct);

    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
    HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2);
}

/* ========== GPIO 初始化 ========== */
static void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    /* PA1 LED 输出 */
    GPIO_InitStruct.Pin = GPIO_PIN_1;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* PC13 Boot 按键输入 */
    GPIO_InitStruct.Pin = GPIO_PIN_13;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);
}

/* ========== USART1 初始化 ========== */
static void MX_USART1_UART_Init(void)
{
    huart1.Instance = USART1;
    huart1.Init.BaudRate = 115200;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    HAL_UART_Init(&huart1);
}

/* ========== printf 重定向 ========== */
int fputc(int ch, FILE *f)
{
    HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1, 100);
    return ch;
}

/* ========== 请求进入 Bootloader 升级 ========== */
static void RequestBootloaderUpdate(void)
{
    /* Bootloader Config 区地址 — 与 bootloader.h 保持一致 */
#define CONFIG_ADDR     0x08018000UL
#define BOOT_MAGIC      0xA5A5A5A5UL

    typedef struct __attribute__((packed)) {
        uint32_t magic;
        uint32_t boot_reason;
        uint32_t app_a_valid;
        uint32_t app_b_valid;
        uint32_t boot_count;
        uint32_t update_retry_count;
        uint32_t reserved[56];
    } BootConfig_t;

    BootConfig_t cfg;
    uint32_t i;

    /* 读取当前配置 */
    for (i = 0; i < sizeof(BootConfig_t) / 4; i++) {
        ((uint32_t *)&cfg)[i] = *(volatile uint32_t *)(CONFIG_ADDR + i * 4);
    }

    printf("请求进入 Bootloader 升级模式...\r\n");

    /* 设置升级请求标志 */
    cfg.magic = BOOT_MAGIC;
    cfg.boot_reason = 0x01;      /* BOOT_REASON_UPDATE_REQ */

    /* 写入 Config 区 */
    HAL_FLASH_Unlock();
    /* 擦除配置页 */
    FLASH_EraseInitTypeDef erase = {
        .TypeErase = FLASH_TYPEERASE_PAGES,
        .PageAddress = CONFIG_ADDR,
        .NbPages = 1,
    };
    uint32_t page_err;
    HAL_FLASHEx_Erase(&erase, &page_err);

    /* 写入配置 */
    for (i = 0; i < sizeof(BootConfig_t) / 4; i++) {
        HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD,
                          CONFIG_ADDR + i * 4,
                          ((uint32_t *)&cfg)[i]);
    }
    HAL_FLASH_Lock();

    printf("复位进入 Bootloader...\r\n");
    HAL_Delay(100);

    /* 系统复位 */
    NVIC_SystemReset();
}

/* ========== 主函数 ========== */
int main(void)
{
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_USART1_UART_Init();

    printf("\r\n========================================\r\n");
    printf("  Hello from APP! v%d.%d.%d\r\n",
           APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_VERSION_PATCH);
    printf("  Running at 0x08008000\r\n");
    printf("  Built: " __DATE__ " " __TIME__ "\r\n");
    printf("========================================\r\n");

    uint32_t counter = 0;

    while (1) {
        /* LED 闪烁 */
        HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_1);

        printf("APP 运行中... [%lu]\r\n", counter++);

        /* 检测 Boot 按键 (PC13 low) — 请求进入升级模式 */
        if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_13) == GPIO_PIN_RESET) {
            HAL_Delay(50);  /* 消抖 */
            if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_13) == GPIO_PIN_RESET) {
                RequestBootloaderUpdate();
            }
        }

        HAL_Delay(1000);
    }
}

/* ========== HAL MSP 回调 ========== */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    if (huart->Instance == USART1) {
        __HAL_RCC_USART1_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();
        GPIO_InitStruct.Pin = GPIO_PIN_9;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
        GPIO_InitStruct.Pin = GPIO_PIN_10;
        GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
    }
}

void Error_Handler(void)
{
    __disable_irq();
    while (1) {
        for (volatile uint32_t i = 0; i < 500000; i++);
    }
}

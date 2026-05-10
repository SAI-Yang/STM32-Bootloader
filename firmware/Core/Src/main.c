/**
 * @file    main.c
 * @brief   STM32F103C8T6 IAP Bootloader 主程序
 * @author  刘赛扬
 * @date    2026-05-11
 *
 * ========== 启动状态机 ==========
 *
 *                 上电/复位
 *                    │
 *                    ▼
 *           ┌─────────────────────┐
 *           │  Init: 时钟/外设/GPIO│
 *           └─────────┬───────────┘
 *                     │
 *                     ▼
 *           ┌─────────────────────┐
 *           │  Check Boot Reason  │◄──── GPIO 检测强制进 BL
 *           └─────────┬───────────┘
 *                     │
 *                     ▼
 *           ┌─────────────────────┐
 *           │  Validate App A     │──有效──► Jump to App A
 *           └─────────┬───────────┘
 *                     │ 无效
 *                     ▼
 *           ┌─────────────────────┐
 *           │  Validate App B     │──有效──► Fix App A + Jump to App B
 *           └─────────┬───────────┘
 *                     │ 无效
 *                     ▼
 *           ┌─────────────────────────────────────┐
 *           │  Enter Bootloader Mode              │
 *           │  • USART/USB-CDC/SD 卡等待固件      │
 *           │  • 超时自动尝试再次跳转              │
 *           └─────────────────────────────────────┘
 *
 * ================================================
 */

#include "bootloader.h"
#include "flash_driver.h"
#include "crc32.h"
#include "aes128.h"
#include "firmware_info.h"
#include "startup.h"
#include "usart_loader.h"
#include "usbd_loader.h"
#include "sd_loader.h"
#include "stm32f1xx_hal.h"

/* ========== 全局变量 ========== */
static UART_HandleTypeDef huart1;
static BootConfig_t boot_config;
static volatile uint32_t g_bl_timeout = 0;
static volatile uint8_t  g_fw_ready   = 0;     /* 固件接收完成标志 */

/* AES 上下文 */
static uint8_t aes_ctx[AES_EXPANDED_KEY_SIZE];

/* 固件接收缓冲区 (接收加密固件) */
static uint8_t fw_buffer[APP_A_SIZE];
static uint32_t fw_received_len = 0;

/* ========== HAL 基本初始化 ========== */

static void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    /* HSE 8MHz → PLL → 72MHz */
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    RCC_OscInitStruct.HSEState = RCC_HSE_ON;
    RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
        Error_Handler();
    }

    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;    /* APB1 = 36MHz */
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;    /* APB2 = 72MHz */
    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK) {
        Error_Handler();
    }
}

static void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    /* BOOT0 引脚检测 — PC13 作为 Boot 按键（低电平进入 BL） */
    GPIO_InitStruct.Pin = GPIO_PIN_13;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

    /* LED 指示 — PA1 输出 */
    GPIO_InitStruct.Pin = GPIO_PIN_1;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
}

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
    if (HAL_UART_Init(&huart1) != HAL_OK) {
        Error_Handler();
    }
}

/* ========== GPIO 检测 Boot 按键 ========== */
static int IsBootButtonPressed(void)
{
    /* PC13 低电平表示按下 */
    return (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_13) == GPIO_PIN_RESET);
}

/* ========== Config 区读写 ========== */
static void LoadBootConfig(void)
{
    Flash_ReadBuffer(CONFIG_ADDR, (uint8_t *)&boot_config, sizeof(BootConfig_t));
    if (boot_config.magic != BOOT_MAGIC) {
        /* 首次启动或配置区无效，初始化默认值 */
        memset(&boot_config, 0, sizeof(BootConfig_t));
        boot_config.magic = BOOT_MAGIC;
        boot_config.boot_reason = BOOT_REASON_NORMAL;
        boot_config.app_a_valid = 0;
        boot_config.app_b_valid = 0;
        boot_config.boot_count = 0;
        boot_config.update_retry_count = 0;
    }
    boot_config.boot_count++;
}

static void SaveBootConfig(void)
{
    Flash_ErasePage(CONFIG_ADDR);
    Flash_WriteBuffer(CONFIG_ADDR, (uint8_t *)&boot_config, sizeof(BootConfig_t));
}

/* ========== 固件校验 ========== */
static int ValidateFirmware(uint32_t addr, uint32_t size)
{
    FirmwareHeader_t hdr;
    uint8_t buf[64];
    int ret;

    /* 读取固件头 */
    Flash_ReadBuffer(addr, buf, FW_HEADER_SIZE);
    memcpy(&hdr, buf, sizeof(FirmwareHeader_t));

    /* 验证魔数 */
    ret = FirmwareInfo_Validate(&hdr);
    if (ret != 0) return 0;

    /* 验证 CRC */
    ret = FirmwareInfo_VerifyCRC(&hdr, (const uint8_t *)(addr + FW_HEADER_SIZE));
    if (ret != 0) return 0;

    return 1;
}

/* ========== 固件解密（如加密） ========== */
static int DecryptFirmware(const uint8_t *encrypted, uint32_t enc_len,
                            uint8_t *decrypted, uint32_t *dec_len)
{
    AES128_DecryptBuffer(aes_ctx, encrypted, enc_len, decrypted, dec_len);
    return 0;
}

/* ========== 擦除并写入 APP 区 ========== */
static FlashError_t ProgramFirmware(uint32_t app_addr, const uint8_t *data, uint32_t len)
{
    FlashError_t err;

    /* 擦除 APP 区 */
    err = Flash_EraseRange(app_addr, app_addr + APP_A_SIZE);
    if (err != FLASH_OK) return err;

    /* 写入固件数据 */
    err = Flash_WriteBuffer(app_addr, data, len);
    if (err != FLASH_OK) return err;

    return FLASH_OK;
}

/* ========== 修复 App A（从 App B 复制） ========== */
static int RepairAppA(void)
{
    uint8_t buf[FLASH_PAGE_SIZE];
    uint32_t offset;
    FlashError_t err;

    BL_PRINT("正在从 App B 修复 App A...");

    err = Flash_EraseRange(APP_A_ADDR, APP_A_ADDR + APP_A_SIZE);
    if (err != FLASH_OK) return -1;

    for (offset = 0; offset < APP_A_SIZE; offset += FLASH_PAGE_SIZE) {
        Flash_ReadBuffer(APP_B_ADDR + offset, buf, FLASH_PAGE_SIZE);
        err = Flash_WriteBuffer(APP_A_ADDR + offset, buf, FLASH_PAGE_SIZE);
        if (err != FLASH_OK) return -1;
    }

    BL_PRINT("App A 修复完成");
    return 0;
}

/* ========== 固件接收回调（USART / USB-CDC 共用） ========== */
static void OnCommandReceived(uint8_t cmd, const uint8_t *data, uint16_t len)
{
    switch (cmd) {
    case CMD_GET_INFO: {
        /* 返回 Bootloader 信息 */
        uint8_t info[32];
        info[0] = FW_VERSION_MAJOR;
        info[1] = FW_VERSION_MINOR;
        info[2] = FW_VERSION_PATCH;
        info[3] = BL_SIZE / 1024;
        /* 标记 app_a_valid / app_b_valid */
        info[4] = boot_config.app_a_valid ? 1 : 0;
        info[5] = boot_config.app_b_valid ? 1 : 0;
        if (huart1.Instance) {
            USART_Loader_SendResponse(CMD_GET_INFO, RESP_OK, info, 16);
        }
        break;
    }
    case CMD_ERASE_FLASH: {
        /* 擦除目标 APP 区 */
        uint32_t target_addr;
        if (len >= 4) {
            memcpy(&target_addr, data, 4);
        } else {
            target_addr = APP_A_ADDR;
        }

        FlashError_t err;
        if (target_addr == APP_A_ADDR) {
            err = Flash_EraseRange(APP_A_ADDR, APP_A_ADDR + APP_A_SIZE);
        } else if (target_addr == APP_B_ADDR) {
            err = Flash_EraseRange(APP_B_ADDR, APP_B_ADDR + APP_B_SIZE);
        } else {
            if (huart1.Instance)
                USART_Loader_SendResponse(CMD_ERASE_FLASH, RESP_ADDR_ERROR, NULL, 0);
            break;
        }

        uint8_t status = (err == FLASH_OK) ? RESP_OK : RESP_ERROR;
        if (huart1.Instance)
            USART_Loader_SendResponse(CMD_ERASE_FLASH, status, NULL, 0);

        if (err == FLASH_OK) {
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_SET);
            HAL_Delay(100);
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);
        }
        break;
    }
    case CMD_WRITE_DATA: {
        /* 帧数据: [4B 偏移地址] + [加密固件块] */
        if (len < 4) {
            if (huart1.Instance)
                USART_Loader_SendResponse(CMD_WRITE_DATA, RESP_ERROR, NULL, 0);
            break;
        }
        uint32_t offset;
        memcpy(&offset, data, 4);
        uint16_t payload_len = len - 4;

        if (offset + payload_len > sizeof(fw_buffer)) {
            if (huart1.Instance)
                USART_Loader_SendResponse(CMD_WRITE_DATA, RESP_ADDR_ERROR, NULL, 0);
            break;
        }

        memcpy(fw_buffer + offset, data + 4, payload_len);
        fw_received_len = offset + payload_len;

        if (huart1.Instance)
            USART_Loader_SendResponse(CMD_WRITE_DATA, RESP_OK, NULL, 0);
        break;
    }
    case CMD_VERIFY: {
        /* 校验：解密 → CRC 验证 */
        if (fw_received_len == 0) {
            if (huart1.Instance)
                USART_Loader_SendResponse(CMD_VERIFY, RESP_ERROR, NULL, 0);
            break;
        }

        /* 解密固件 */
        uint32_t dec_len = 0;
        uint8_t dec_fw[APP_A_SIZE];
        int ret = DecryptFirmware(fw_buffer, fw_received_len, dec_fw, &dec_len);
        if (ret != 0) {
            if (huart1.Instance)
                USART_Loader_SendResponse(CMD_VERIFY, RESP_ERROR, NULL, 0);
            break;
        }

        /* 验证固件头 */
        FirmwareHeader_t *hdr = (FirmwareHeader_t *)dec_fw;
        ret = FirmwareInfo_Validate(hdr);
        if (ret != 0) {
            if (huart1.Instance)
                USART_Loader_SendResponse(CMD_VERIFY, RESP_CRC_ERROR, NULL, 0);
            break;
        }

        /* 验证 CRC */
        ret = FirmwareInfo_VerifyCRC(hdr, dec_fw + FW_HEADER_SIZE);
        if (ret != 0) {
            if (huart1.Instance)
                USART_Loader_SendResponse(CMD_VERIFY, RESP_CRC_ERROR, NULL, 0);
            break;
        }

        /* 编程到目标地址 */
        uint32_t target = hdr->target_addr;
        FlashError_t ferr = ProgramFirmware(target, dec_fw, dec_len);
        if (ferr != FLASH_OK) {
            if (huart1.Instance)
                USART_Loader_SendResponse(CMD_VERIFY, RESP_ERROR, NULL, 0);
            break;
        }

        /* 更新启动标志 */
        if (target == APP_A_ADDR) {
            boot_config.app_a_valid = 1;
        } else if (target == APP_B_ADDR) {
            boot_config.app_b_valid = 1;
        }
        SaveBootConfig();

        g_fw_ready = 1;
        if (huart1.Instance)
            USART_Loader_SendResponse(CMD_VERIFY, RESP_OK, NULL, 0);
        break;
    }
    case CMD_JUMP_TO_APP: {
        /* 跳转到 APP */
        uint32_t target_addr = APP_A_ADDR;
        if (len >= 4) {
            memcpy(&target_addr, data, 4);
        }
        /* 先发响应，再跳转 */
        if (huart1.Instance)
            USART_Loader_SendResponse(CMD_JUMP_TO_APP, RESP_OK, NULL, 0);
        HAL_Delay(50);
        JumpToApp(target_addr);
        break;
    }
    case CMD_GET_VERSION: {
        uint8_t ver[4];
        uint32_t v = FW_VERSION(FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH);
        memcpy(ver, &v, 4);
        if (huart1.Instance)
            USART_Loader_SendResponse(CMD_GET_VERSION, RESP_OK, ver, 4);
        break;
    }
    default:
        if (huart1.Instance)
            USART_Loader_SendResponse(cmd, RESP_ERROR, NULL, 0);
        break;
    }
}

/* ========== SD 卡升级处理 ========== */
static int ProcessSDFirmware(void)
{
    uint8_t buf[APP_A_SIZE];
    uint32_t read_len = 0;

    BL_PRINT("检测 SD 卡固件...");

    if (SD_Loader_Init() != SD_OK) {
        BL_PRINT("SD 卡初始化失败");
        return -1;
    }

    if (SD_Loader_ReadFirmware(buf, sizeof(buf), &read_len) != SD_OK) {
        BL_PRINT("读取 SD 卡固件失败");
        SD_Loader_DeInit();
        return -1;
    }

    /* 解密 */
    uint32_t dec_len = 0;
    uint8_t dec_fw[APP_A_SIZE];
    if (DecryptFirmware(buf, read_len, dec_fw, &dec_len) != 0) {
        BL_PRINT("固件解密失败");
        SD_Loader_DeInit();
        return -1;
    }

    /* 验证 */
    FirmwareHeader_t *hdr = (FirmwareHeader_t *)dec_fw;
    if (FirmwareInfo_Validate(hdr) != 0) {
        BL_PRINT("固件头无效");
        SD_Loader_DeInit();
        return -1;
    }

    /* 编程到备份区首选项（SD 卡固件优先写入 App B，再交换） */
    FlashError_t ferr = ProgramFirmware(APP_B_ADDR, dec_fw, dec_len);
    if (ferr != FLASH_OK) {
        BL_PRINT("固件写入失败");
        SD_Loader_DeInit();
        return -1;
    }

    boot_config.app_b_valid = 1;
    SaveBootConfig();

    BL_PRINT("SD 卡固件升级完成");
    SD_Loader_DeInit();
    return 0;
}

/* ========== 主函数 ========== */
int main(void)
{
    /* HAL 库初始化 */
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();

    /* LED 指示 — 启动中 */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_SET);

    /* 配置 USART1 */
    MX_USART1_UART_Init();

    /* AES 初始化 */
    AES128_Init(AES_DEFAULT_KEY, aes_ctx);

    /* Flash 驱动初始化 */
    Flash_Init();

    /* 加载启动配置 */
    LoadBootConfig();

    BL_PRINT("========================================");
    BL_PRINT("  STM32F103 IAP Bootloader v%d.%d.%d",
             FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH);
    BL_PRINT("  Boot count: %lu", boot_config.boot_count);
    BL_PRINT("========================================");

    /* ========== 启动决策 ========== */
    int force_bl = IsBootButtonPressed();
    int app_a_ok = ValidateFirmware(APP_A_ADDR, APP_A_SIZE);
    int app_b_ok = ValidateFirmware(APP_B_ADDR, APP_B_SIZE);

    boot_config.app_a_valid = app_a_ok ? 1 : 0;
    boot_config.app_b_valid = app_b_ok ? 1 : 0;
    SaveBootConfig();

    BL_PRINT("App A: %s | App B: %s | Force BL: %s",
             app_a_ok ? "有效" : "无效",
             app_b_ok ? "有效" : "无效",
             force_bl ? "是" : "否");

    if (!force_bl && boot_config.boot_reason != BOOT_REASON_UPDATE_REQ) {
        /* 正常启动：优先 App A，次优先 App B */
        if (app_a_ok) {
            BL_PRINT("App A 有效，正在跳转...");
            JumpToApp(APP_A_ADDR);
        }

        if (app_b_ok) {
            BL_PRINT("App A 无效，App B 有效。修复 A 后跳转到 B...");
            if (RepairAppA() == 0) {
                boot_config.app_a_valid = 1;
                SaveBootConfig();
            }
            JumpToApp(APP_B_ADDR);
        }
    } else {
        BL_PRINT("强制进入 Bootloader 模式（按键或升级请求）");
    }

    /* ========== Bootloader 模式 ========== */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);

    /* 初始化通信模块 */
    USART_Loader_Init(&huart1, OnCommandReceived);
    USART_Loader_Start();

    /* 尝试检测 SD 卡固件 */
    ProcessSDFirmware();

    BL_PRINT("等待固件传输... (USART1: 115200)");

    /* 主循环 — 等待固件 */
    g_bl_timeout = HAL_GetTick();
    while (1) {
        if (g_fw_ready) {
            BL_PRINT("固件就绪，5 秒后跳转...");
            HAL_Delay(5000);

            /* 标记正常启动原因，跳转 */
            boot_config.boot_reason = BOOT_REASON_NORMAL;
            SaveBootConfig();
            JumpToApp(APP_A_ADDR);
        }

        /* LED 闪烁指示 BL 模式 */
        HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_1);
        HAL_Delay(500);

        /* 超时后重试跳转（如果配置了有效固件） */
        if ((HAL_GetTick() - g_bl_timeout) > 30000) {
            if (IsValidApp(APP_A_ADDR)) {
                JumpToApp(APP_A_ADDR);
            } else if (IsValidApp(APP_B_ADDR)) {
                JumpToApp(APP_B_ADDR);
            }
            g_bl_timeout = HAL_GetTick();
        }
    }
}

/* ========== HAL 错误处理 ========== */
void Error_Handler(void)
{
    __disable_irq();
    /* LED 快闪指示错误 */
    while (1) {
        HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_1);
        /* 简单的忙等待，不要在错误处理中依赖 HAL_Delay */
        for (volatile uint32_t i = 0; i < 500000; i++);
    }
}

/* ========== HAL MSP 初始化回调 ========== */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    if (huart->Instance == USART1) {
        __HAL_RCC_USART1_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();

        /* PA9 TX, PA10 RX */
        GPIO_InitStruct.Pin = GPIO_PIN_9;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

        GPIO_InitStruct.Pin = GPIO_PIN_10;
        GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
    }
}

void HAL_UART_MspDeInit(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1) {
        __HAL_RCC_USART1_CLK_DISABLE();
        HAL_GPIO_DeInit(GPIOA, GPIO_PIN_9 | GPIO_PIN_10);
    }
}

/* ========== HAL 弱符号覆盖 ========== */
#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
    BL_PRINT("Assert: %s:%lu", file, line);
    Error_Handler();
}
#endif

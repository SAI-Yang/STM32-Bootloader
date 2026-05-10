# STM32F103C8T6 IAP Bootloader

**In-Application Programming** 在线升级 Bootloader，支持固件加密、双备份安全启动、多方式固件传输。

## 功能特性

- **双备份安全启动**: App A / App B 双区冗余，主区损坏自动从备份区启动并修复
- **固件加密传输**: AES-128 ECB 加密固件，防止固件被窃取/逆向
- **多传输方式**: USART1 / USB-CDC / SD 卡 (SPI+FATFS) 三种固件传输方式
- **CRC32 完整性校验**: 标准 IEEE 802.3 CRC32 查表法校验
- **回滚保护**: 升级失败自动回滚到旧版本
- **固件头元信息**: 包含版本号、CRC32、目标地址、编译时间等
- **GPIO 强制 Bootloader**: PC13 按键检测，按下强制进入升级模式
- **APP 请求升级**: APP 端可设置标志复位进入 Bootloader

## Flash 布局

```
STM32F103C8T6 (64KB Flash, 20KB SRAM)

0x08000000  +---------------------------+
            |  Bootloader 区            |  32KB
            |  (0x0000 - 0x7FFF)        |
0x08008000  +---------------------------+
            |  App Slot A (主固件)      |  32KB
            |  (0x8000 - 0xFFFF)        |
0x08010000  +---------------------------+
            |  App Slot B (备份固件)    |  32KB
            |  (0x10000 - 0x17FFF)      |
0x08018000  +---------------------------+
            |  Config/Flag 区           |  4KB
            |  (启动标志/固件信息)      |
0x08019000  +---------------------------+
            |  剩余 Flash (用户数据区)  |  28KB
            |  (0x19000 - 0x1FFFF)      |
0x0801FFFF  +---------------------------+
```

## 项目结构

```
stm32-bootloader/
├── firmware/                     # MCU 端固件
│   ├── Core/
│   │   ├── Inc/                  # 头文件 (9个)
│   │   │   ├── bootloader.h      # 主头文件: 宏/地址/标志/密钥
│   │   │   ├── flash_driver.h    # Flash 驱动接口
│   │   │   ├── crc32.h           # CRC32 校验
│   │   │   ├── aes128.h          # AES-128 加密/解密
│   │   │   ├── usart_loader.h    # USART 接收协议
│   │   │   ├── usbd_loader.h     # USB-CDC 接收
│   │   │   ├── sd_loader.h       # SD 卡读取 (FATFS)
│   │   │   ├── firmware_info.h   # 固件信息结构体
│   │   │   └── startup.h         # 启动跳转
│   │   └── Src/                  # 源文件 (9个)
│   │       ├── main.c            # 主程序: 启动状态机
│   │       ├── flash_driver.c    # Flash 驱动实现
│   │       ├── crc32.c           # CRC32 查表法
│   │       ├── aes128.c          # AES-128 完整实现
│   │       ├── usart_loader.c    # 串口通信协议
│   │       ├── usbd_loader.c     # USB-CDC 集成层
│   │       ├── sd_loader.c       # SD 卡 + FATFS
│   │       ├── firmware_info.c   # 固件头操作
│   │       └── startup.c         # 跳转逻辑
│   └── app_template/             # APP 模板 (测试用)
│       ├── main.c                # APP 主程序 (LED+串口+升级请求)
│       └── STM32F103C8T6_FLASH.ld # 修改后的链接脚本
├── host_tool/                    # PC 端固件发送工具
│   ├── main.py                   # Python CLI 工具
│   └── requirements.txt          # 依赖: pyserial, tqdm, pycryptodome
├── docs/                         # 文档
│   ├── bootloader_flow.md        # 启动流程/状态机
│   ├── protocol.md               # 通信协议定义
│   ├── flash_layout.md           # Flash 布局说明
│   └── encryption.md             # 加密方案说明
└── README.md                     # 本文件
```

## 启动流程

```mermaid
graph TD
    A[上电/复位] --> B[HAL 初始化]
    B --> C{GPIO 检测<br>PC13 按下?}
    C -->|是| D[强制 Bootloader]
    C -->|否| E{检查启动原因}
    E -->|UPDATE_REQ| D
    E -->|NORMAL| F{验证 App A}
    F -->|有效| G[跳转到 App A]
    F -->|无效| H{验证 App B}
    H -->|有效| I[修复 App A<br>跳转到 App B]
    H -->|无效| D
    D --> J[初始化通信<br>USART/USB/SD]
    J --> K[主循环等待]
    K -->|收到固件| L[解密→校验→写入]
    K -->|超时30s| M[重试跳转]
    K -->|检测SD卡| N[读取SD固件→写B区]
    L --> O[5s后跳转APP]
```

## 通信协议

自定义二进制协议，帧结构:

```
请求: [SYNC0:0xAA][SYNC1:0x55][CMD][LEN:2B][DATA:N][CRC32:4B]
响应: [SYNC0:0xAA][SYNC1:0x55][CMD][STATUS][LEN:2B][DATA:N][CRC32:4B]
```

### 命令集

| 命令 | 码值 | 说明 |
|------|------|------|
| CMD_GET_INFO | 0x01 | 获取 Bootloader 信息 |
| CMD_ERASE_FLASH | 0x10 | 擦除 Flash 区 |
| CMD_WRITE_DATA | 0x11 | 写入固件数据块 |
| CMD_VERIFY | 0x12 | 校验并编程 |
| CMD_JUMP_TO_APP | 0x20 | 跳转到 APP |
| CMD_GET_VERSION | 0x30 | 获取版本号 |

详细协议见 `docs/protocol.md`

## 编译烧录

### 1. 编译 Bootloader

**Keil MDK:**
1. 新建项目，选择 STM32F103C8
2. 将 `firmware/Core/Inc/` 和 `firmware/Core/Src/` 加入项目
3. 添加 STM32F1xx HAL 库 (CubeMX 可自动生成)
4. Flash 起始地址: `0x08000000`，大小: 32KB
5. 编译生成 `bootloader.hex`

**GCC (CubeIDE):**
1. 创建新项目或用现有 CubeMX 项目
2. 替换/添加源文件
3. 链接脚本 Flash 起始地址: `0x08000000`

### 2. 编译 APP

1. 使用 `firmware/app_template/STM32F103C8T6_FLASH.ld` 作为链接脚本
2. 添加编译定义: `VECT_TAB_OFFSET=0x8000`
3. 编译生成 `.bin` 文件

### 3. 烧录 Bootloader

```
# 使用 ST-Link (OpenOCD)
openocd -f interface/stlink.cfg -f target/stm32f1x.cfg \
  -c "program bootloader.hex verify reset exit"

# 使用 ST-Link (STM32 Programmer)
STM32_Programmer_CLI -c port=SWD -w bootloader.hex 0x08000000
```

### 4. 发送固件

```
# 安装依赖
pip install -r host_tool/requirements.txt

# 发送未加密固件
python host_tool/main.py --port COM3 --file app.bin --version 1.0.0

# 发送加密固件
python host_tool/main.py --port COM3 --file app.bin --encrypt --version 1.0.1

# 使用自定义密钥
python host_tool/main.py --port COM3 --file app.bin --encrypt \
    --key 0123456789ABCDEF0123456789ABCDEF

# 仅查看固件信息
python host_tool/main.py --info-only --file app.bin
```

## APP 开发注意事项

1. **向量表偏移**: APP 必须设置 `VECT_TAB_OFFSET=0x8000`
   - 方法 1: 编译器定义 `VECT_TAB_OFFSET=0x8000`
   - 方法 2: 在 `system_stm32f1xx.c` 中修改

2. **链接脚本**: Flash 起始地址改为 `0x08008000`

3. **中断向量**: 确保 APP 有自己的完整中断向量表

4. **升级触发**: APP 可通过以下方式触发升级:
   - 调用 `NVIC_SystemReset()` 前写入升级标志到 Config 区
   - 见 `app_template/main.c` 的 `RequestBootloaderUpdate()` 函数

## 安全特性

| 特性 | 说明 |
|------|------|
| AES-128 加密 | 固件加密传输，防止窃听 |
| CRC32 校验 | 传输完整性和固件完整性双重校验 |
| 固件头魔数 | 防止随机数据被误识别为固件 |
| 地址范围检查 | 写入地址必须在有效 Flash 范围内 |
| 写入前擦除 | 确保 Flash 写入正确性 |
| 写入后验证 | 读回对比，检测写入错误 |

## 双备份安全启动机制

```
条件                         动作
App A 有效                   直接启动 App A
App A 无效, App B 有效       从 B 修复 A，启动 B
App A/B 都无效               进入 Bootloader 等待固件
升级过程掉电                 下次启动 App B 有效 → 从 B 修复 A
升级成功                     更新 app_a_valid 标志
```

## 硬件接线

### USART1 方式

| 引脚 | 功能 | 连接 |
|------|------|------|
| PA9 | USART1 TX | USB-TTL RX |
| PA10 | USART1 RX | USB-TTL TX |
| GND | GND | USB-TTL GND |

### USB-CDC 方式

| 引脚 | 功能 |
|------|------|
| PA11 | USB DM |
| PA12 | USB DP |

### SD 卡方式 (SPI1)

| 引脚 | 功能 |
|------|------|
| PA5 | SPI1 SCK |
| PA6 | SPI1 MISO |
| PA7 | SPI1 MOSI |
| PA4 | CS |

### 其他

| 引脚 | 功能 |
|------|------|
| PA1 | LED 指示 (BL 模式闪烁) |
| PC13 | Boot 按键 (低电平进入 BL) |
| PA9/PA10 | SWD (调试) |

## 依赖

### MCU 端
- STM32F1xx HAL 库 (CubeMX 生成)
- FATFS (用于 SD 卡，可选)
- USB 设备库 (用于 USB-CDC，可选)

### PC 端
- Python 3.8+
- pyserial
- tqdm
- pycryptodome

## 测试方法

1. **烧录 Bootloader** 到 STM32F103C8T6
2. **编译 APP 模板**，生成 `app.bin`
3. 连接串口，**发送固件**:
   ```bash
   python host_tool/main.py --port COM3 --file app.bin --version 1.0.0
   ```
4. 观察串口输出、LED 闪烁
5. 按下 PC13 按键，观察进入 Bootloader 模式
6. 发送新版本固件，观察升级过程

## License

本项目仅供学习交流使用。

## 参考资料

- [STM32F103x8/xB Reference Manual (RM0008)](https://www.st.com/resource/en/reference_manual/rm0008-stm32f101xx-stm32f102xx-stm32f103xx-stm32f105xx-and-stm32f107xx-advanced-armbased-32bit-mcus-stmicroelectronics.pdf)
- [AN4657 - STM32 in-application programming (IAP) using USART](https://www.st.com/resource/en/application_note/an4657-stm32-inapplication-programming-iap-using-a-usart-stmicroelectronics.pdf)
- [tiny-AES-c](https://github.com/kokke/tiny-AES-c) — AES 算法参考实现

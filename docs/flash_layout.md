# Flash 布局详细说明

## 存储器映射

```
0x08000000  +---------------------------+
            |  Bootloader 区            |  32KB
            |  固件: bootloader.bin     |  (0x0000 - 0x7FFF)
            |  - 中断向量表             |
            |  - BL 主程序              |
            |  - Flash 驱动             |
            |  - CRC32/AES/通信协议     |
0x08008000  +---------------------------+
            |  App Slot A (主固件)      |  32KB
            |  固件: app_a.bin          |  (0x8000 - 0xFFFF)
            |  - 中断向量表             |
            |  - APP 主程序             |
            |  - APP 功能代码           |
0x08010000  +---------------------------+
            |  App Slot B (备份固件)    |  32KB
            |  固件: app_b.bin          |  (0x10000 - 0x17FFF)
            |  - 中断向量表             |
            |  - APP 备份               |
0x08018000  +---------------------------+
            |  Config/Flag 区           |  4KB
            |  数据结构: BootConfig_t   |  (0x18000 - 0x18FFF)
            |  - magic: 启动标志        |
            |  - boot_reason: 启动原因  |
            |  - app_a_valid: A 有效    |
            |  - app_b_valid: B 有效    |
            |  - boot_count: 启动次数   |
            |  - update_retry_count     |
            |  - reserved               |
0x08019000  +---------------------------+
            |  剩余 Flash (用户数据)    |  28KB
            |  (0x19000 - 0x1FFFF)      |
            |  - 日志记录               |
            |  - 校准参数               |
            |  - 用户配置               |
0x0801FFFF  +---------------------------+
```

## 分区特性

| 分区 | 起始地址 | 大小 | 页数 (1KB) | 保护策略 |
|------|---------|------|-----------|---------|
| Bootloader | 0x08000000 | 32KB | 32 | 写保护 (烧录后锁定) |
| App Slot A | 0x08008000 | 32KB | 32 | 升级时擦除重写 |
| App Slot B | 0x08010000 | 32KB | 32 | 仅回滚或修复时写 |
| Config | 0x08018000 | 4KB | 4 | 每次启动后更新 |
| User Data | 0x08019000 | 28KB | 28 | 应用层管理 |

## 启动决策逻辑

```
1. 检查 Config 区 magic = 0xA5A5A5A5?
   ├─ 否 → 初始化为默认值
   └─ 是 → 读取 boot_reason

2. GPIO 检测 (PC13) 是否按下?
   ├─ 是 → 强制进入 Bootloader
   └─ 否 → 继续

3. boot_reason == UPDATE_REQ?
   ├─ 是 → 进入 Bootloader (升级模式)
   └─ 否 → 正常启动

4. 验证 App A 有效性:
   ├─ 有效 → 跳转到 App A
   └─ 无效 → 验证 App B:
       ├─ 有效 → 从 B 修复 A → 跳转到 B
       └─ 无效 → 进入 Bootloader (等待固件)
```

## App 有效性判断标准

1. **向量表检查**:
   - 栈指针 (向量表[0]) 在 SRAM 范围: 0x20000000 ~ 0x20005000
   - 复位向量 (向量表[1]) 在 Flash 范围: 0x08000000 ~ 0x0801FFFF

2. **Flash 内容检查**:
   - 非全 0xFFFFFFFF (擦除态)
   - 非全 0x00000000

3. **固件头检查** (仅用于升级后的首次启动验证):
   - magic = "FWMR" (0x46574D52)
   - firmware_size 在合理范围
   - target_addr 匹配预期地址
   - CRC32 校验通过

## 写保护策略

生产环境下，烧录 Bootloader 后应通过 HAL Flash 选项字节锁定 Bootloader 区，防止误写：

```c
// 在 Bootloader 初始化中加入写保护：
HAL_FLASH_Unlock();
// 设置写保护: 前 32 页 (Bootloader 区)
// WRPR 寄存器: 每 bit 保护 4 页
// 保护页 0-31 → bit0-bit7 全 1
FLASH->WRPR = 0xFF;  // 保护前 32KB
HAL_FLASH_Lock();
```

注意: 设置写保护后，Bootloader 自身也无法擦除，需要通过选项字节擦除才能解除。

# Bootloader 启动流程与状态机

## 启动状态机

```
                    +----------------+
                    |   上电 / 复位  |
                    +-------+--------+
                            |
                    +-------v--------+
                    |   HAL 初始化   |
                    |  时钟 72MHz    |
                    |  GPIO/LED      |
                    |  USART1 115200 |
                    |  AES 初始化    |
                    |  Flash 驱动    |
                    |  加载配置      |
                    +-------+--------+
                            |
                    +-------v--------+
                    |  GPIO 检测     |
                    |  (PC13 按键)   |
                    +-------+--------+
                            |
              +-------------+-------------+
              |                           |
          按下/低电平                  未按下
              |                           |
              v                           v
      +-------+--------+         +-------+--------+
      | Force BL Mode  |         | 检查启动原因   |
      +----------------+         | (boot_reason)  |
              |                  +-------+--------+
              |                          |
              |              +-----------+-----------+
              |              |                       |
              |         UPDATE_REQ              NORMAL
              |              |                       |
              |              v                       v
              |      +-------+--------+     +-------+--------+
              |      | Bootloader     |     | Validate App A |
              |      | Mode (升级)    |     +-------+--------+
              |      +----------------+             |
              |                            +--------+--------+
              |                            |                 |
              |                        有效                无效
              |                            |                 |
              |                            v                 v
              |                    +-------+--------+  +----+--------+
              |                    | Jump to App A  |  | Validate B  |
              |                    +----------------+  +-------+-----+
              |                                                  |
              |                                          +-------+-------+
              |                                          |               |
              |                                      有效              无效
              |                                          |               |
              |                                          v               v
              |                                  +-------+---+  +-------+------+
              |                                  | Fix App A |  | Bootloader    |
              |                                  | Jump to B |  | Mode (等待)  |
              |                                  +-----------+  +-------+------+
              |                                                                  |
              +------------------->   Bootloader Mode  <-------------------------+
                                              |
                                      +-------v--------+
                                      | 初始化通信协议  |
                                      | (USART/USB-CDC) |
                                      | 检测 SD 卡固件  |
                                      +-------+--------+
                                              |
                                      +-------v--------+
                                      |   主循环等待   |
                                      |  LED 闪烁指示  |
                                      |  超时重试跳转  |
                                      +-------+--------+
                                              |
                              +---------------+---------------+
                              |               |               |
                         收到固件         超时 30s       SD 卡检测到
                              |               |               |
                              v               v               v
                      +-------+---+   +-------+---+   +-------+---+
                      | 解密/校验  |   | 重试跳转  |   | 解密/编程  |
                      | 写入 Flash |   | 到 APP    |   | 到 App B  |
                      +-------+---+   +-----------+   +-----------+
                              |
                      +-------v--------+
                      | 等待 5 秒后   |
                      | 跳转到 APP    |
                      +----------------+
```

## 流程图 (Mermaid)

```mermaid
stateDiagram-v2
    [*] --> Init: 上电/复位
    Init --> CheckGPIO: HAL初始化完成
    
    CheckGPIO --> ForceBL: PC13按下
    CheckGPIO --> CheckReason: PC13未按下
    
    ForceBL --> BLMode
    
    CheckReason --> UpdateMode: boot_reason=UPDATE_REQ
    CheckReason --> ValidateA: boot_reason=NORMAL
    
    ValidateA --> JumpA: 有效
    ValidateA --> ValidateB: 无效
    
    ValidateB --> FixAndJumpB: 有效
    ValidateB --> BLMode: 无效
    
    FixAndJumpB --> JumpB
    
    BLMode --> WaitLoop: 初始化通信
    
    WaitLoop --> ReceiveFW: 收到固件
    WaitLoop --> RetryJump: 超时30s
    WaitLoop --> SDFirmware: SD卡检测
    
    ReceiveFW --> DecryptVerify: 解密+验证
    DecryptVerify --> WriteFlash: 校验通过
    WriteFlash --> DelayJump: 等待5s
    DelayJump --> JumpA
    
    SDFirmware --> WriteSlotB: 写入App B
    
    RetryJump --> JumpA: App A有效
    RetryJump --> JumpB: App B有效
    RetryJump --> WaitLoop: 都无效
    
    JumpA --> [*]: 跳转到 App A
    JumpB --> [*]: 跳转到 App B
```

## 状态说明

| 状态 | 说明 | 进入条件 | 退出条件 |
|------|------|---------|---------|
| `Init` | 硬件初始化 | 上电/复位 | 初始化完成 |
| `CheckGPIO` | 检测 Boot 按键 | 初始化后 | GPIO 读完成 |
| `ForceBL` | 强制 Bootloader | PC13 低电平 | 进入 BL 模式 |
| `CheckReason` | 检查启动原因 | GPIO 检测通过 | 确定原因 |
| `ValidateA/B` | 验证固件有效性 | 确定启动原因 | 校验完成 |
| `FixAndJumpB` | 修复 A + 跳转 B | App A 无效 B 有效 | 修复完成 |
| `BLMode` | Bootloader 模式 | 升级请求/都无效 | 收到固件或超时 |
| `WaitLoop` | 主循环等待 | 初始化通信 | 收到固件/超时 |
| `ReceiveFW` | 接收固件 | 收到有效帧 | 解密/校验完成 |
| `DecryptVerify` | 解密+校验 | 固件接收完成 | 写入 Flash |
| `JumpA/B` | 跳转 APP | 条件满足 | 永不返回 |

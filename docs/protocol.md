# 通信协议定义

## 物理层

- **USART1**: PA9(TX), PA10(RX), 115200-8-N-1
- **USB-CDC**: 虚拟串口，波特率无关
- **帧超时**: 3 秒

## 帧结构

所有通信均采用统一的帧结构，主机和 Bootloader 之间双向通信。

### 主机 → Bootloader (请求帧)

```
字节偏移  长度  内容
0        1     SYNC0: 0xAA (帧同步起始)
1        1     SYNC1: 0x55 (帧同步确认)
2        1     CMD: 命令码
3        1     LEN: 数据长度 (低 8 位)
4        1     LEN: 数据长度 (高 8 位)
5        N     DATA: 负载数据 (N = LEN)
5+N      4     CRC32: 从 CMD 到 DATA 结束的 CRC32 校验值
```

最大数据长度: 1024 字节

### Bootloader → 主机 (响应帧)

```
字节偏移  长度  内容
0        1     SYNC0: 0xAA
1        1     SYNC1: 0x55
2        1     CMD: 对应请求的命令码
3        1     STATUS: 状态码
4        1     LEN: 数据长度 (低 8 位)
5        1     LEN: 数据长度 (高 8 位)
6        N     DATA: 附加数据 (可选)
6+N      4     CRC32 校验值
```

## 命令码

| 命令码 | 名称 | 方向 | 说明 |
|--------|------|------|------|
| `0x00` | CMD_NOP | 双向 | 空操作，用于保活 |
| `0x01` | CMD_GET_INFO | H→BL | 获取 Bootloader 信息 |
| `0x10` | CMD_ERASE_FLASH | H→BL | 擦除指定 Flash 区域 |
| `0x11` | CMD_WRITE_DATA | H→BL | 写入固件数据块 |
| `0x12` | CMD_VERIFY | H→BL | 校验并编程固件 |
| `0x20` | CMD_JUMP_TO_APP | H→BL | 跳转到 APP 执行 |
| `0x21` | CMD_SWITCH_SLOT | H→BL | 切换启动槽位 |
| `0x30` | CMD_GET_VERSION | H→BL | 获取 Bootloader 版本号 |

## 响应码

| 响应码 | 名称 | 说明 |
|--------|------|------|
| `0x00` | RESP_OK | 操作成功 |
| `0x01` | RESP_ERROR | 一般错误 |
| `0x02` | RESP_CRC_ERROR | CRC 校验失败 |
| `0x03` | RESP_ADDR_ERROR | 地址错误 |
| `0x04` | RESP_BUSY | 设备忙 |

## 命令详解

### CMD_GET_INFO (0x01)

请求: 无数据

响应 DATA (16 字节):
```
偏移  内容
0     Bootloader 主版本号
1     Bootloader 次版本号
2     Bootloader 补丁版本号
3     Bootloader 大小 (KB)
4     App A 有效标志 (0/1)
5     App B 有效标志 (0/1)
6-15  保留
```

### CMD_ERASE_FLASH (0x10)

请求 DATA (4 字节): 目标起始地址 (小端)

响应: STATUS = RESP_OK 或 RESP_ADDR_ERROR

### CMD_WRITE_DATA (0x11)

请求 DATA (N+4 字节):
```
偏移  长度  内容
0     4     偏移地址 (相对 Flash 区的字节偏移)
4     N     加密固件数据块
```

响应: STATUS = RESP_OK 或 RESP_ERROR

注意: 这是增量写入，多帧按偏移拼接成完整固件。

### CMD_VERIFY (0x12)

请求: 无数据 (Bootloader 使用已经通过 CMD_WRITE_DATA 接收的完整固件)

处理流程:
1. 解密固件 (AES-128 ECB)
2. 解析固件头，验证魔数
3. CRC32 校验固件数据
4. 擦除目标 Flash 区域
5. 写入固件 (含头)
6. 读取验证
7. 更新启动配置 (app_a_valid/app_b_valid)

响应: STATUS = RESP_OK / RESP_CRC_ERROR / RESP_ERROR

### CMD_JUMP_TO_APP (0x20)

请求 DATA (4 字节，可选): 目标跳转地址 (默认 0x08008000)

响应后 50ms 跳转，不会返回。

### CMD_GET_VERSION (0x30)

响应 DATA (4 字节): 版本号 (uint32 小端: major|minor|patch)

## 完整升级流程

```
主机                          Bootloader
  |                               |
  |------- CMD_GET_INFO -------->|  获取 BL 信息
  |<------ RESP + INFO ----------|
  |                               |
  |------- CMD_ERASE_FLASH ----->|  擦除 App A
  |<------ RESP_OK --------------|
  |                               |
  |------- CMD_WRITE_DATA(0)---->|  写入第 1 块 (偏移 0)
  |<------ RESP_OK --------------|
  |------- CMD_WRITE_DATA(256)->|  写入第 2 块 (偏移 256)
  |<------ RESP_OK --------------|
  |        ...                   |  继续写入...
  |------- CMD_WRITE_DATA(N)---->|  写入最后一块
  |<------ RESP_OK --------------|
  |                               |
  |------- CMD_VERIFY ---------->|  解密 + 校验 + 编程
  |<------ RESP_OK --------------|
  |                               |
  |------- CMD_JUMP_TO_APP ----->|  跳转到 APP
  |                               |
```

## 固件文件格式

Bootloader 接收的固件包含 64 字节固件头 + 实际数据:

```
偏移     内容
0-3      魔数 "FWMR" (0x46574D52)
4-7      版本号 (uint32)
8-11     固件数据 CRC32
12-15    固件数据长度
16-19    目标写入地址
20-23    时间戳 (Unix epoch)
24-31    Git commit hash (8 字节，可选)
32-63    保留 (填充 0xFF)
64-...   实际固件数据
```

如果启用加密，则整个文件 (头 + 数据) 被 AES-128 ECB 加密后再传输。

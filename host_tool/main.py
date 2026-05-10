#!/usr/bin/env python3
"""
STM32 IAP Bootloader 固件发送工具

功能:
  - 读取 .bin 固件文件
  - 添加固件头 (FirmwareHeader)
  - AES-128 ECB 加密
  - CRC32 计算
  - 通过串口发送固件到 Bootloader
  - 固件信息解析显示
  - 进度条显示

用法:
  python fw_upload.py --port COM3 --file firmware.bin [选项]

选项:
  --encrypt        加密固件
  --key HEXKEY     AES-128 密钥 (16 字节 HEX，默认使用内置密钥)
  --addr HEXADDR   目标写入地址 (默认 0x08008000)
  --version X.Y.Z  固件版本号 (默认 1.0.0)
  --info-only      仅显示固件信息，不发送
  --no-verify      发送后不校验
  --timeout SEC    串口超时秒数 (默认 5)

示例:
  python fw_upload.py --port COM3 --file app.bin --encrypt --version 1.0.1
  python fw_upload.py --info-only --file app_with_header.bin
"""

import argparse
import struct
import sys
import time
import os
from typing import Optional, Tuple

try:
    import serial
except ImportError:
    print("错误: 需要 pyserial 库。安装: pip install pyserial")
    sys.exit(1)

try:
    from tqdm import tqdm
except ImportError:
    print("错误: 需要 tqdm 库。安装: pip install tqdm")
    sys.exit(1)

try:
    from Crypto.Cipher import AES
    from Crypto.Util.Padding import pad
except ImportError:
    print("错误: 需要 pycryptodome 库。安装: pip install pycryptodome")
    sys.exit(1)


# ========== 协议常量 (与 firmware 端一致) ==========

# Flash 布局
APP_A_ADDR = 0x08008000
APP_B_ADDR = 0x08010000

# 固件头
FW_HEADER_MAGIC = 0x46574D52  # "FWMR"
FW_HEADER_SIZE = 64

# 帧协议
FRAME_SYNC0 = 0xAA
FRAME_SYNC1 = 0x55

# 命令码
CMD_GET_INFO    = 0x01
CMD_ERASE_FLASH = 0x10
CMD_WRITE_DATA  = 0x11
CMD_VERIFY      = 0x12
CMD_JUMP_TO_APP = 0x20
CMD_GET_VERSION = 0x30

# 响应码
RESP_OK         = 0x00
RESP_ERROR      = 0x01
RESP_CRC_ERROR  = 0x02
RESP_ADDR_ERROR = 0x03

# 默认 AES 密钥
DEFAULT_AES_KEY = bytes([
    0x2B, 0x7E, 0x15, 0x16, 0x28, 0xAE, 0xD2, 0xA6,
    0xAB, 0xF7, 0x15, 0x88, 0x09, 0xCF, 0x4F, 0x3C,
])


# ========== CRC32 实现 ==========

CRC32_TABLE = [
    0x00000000, 0x77073096, 0xEE0E612C, 0x990951BA,
    0x076DC419, 0x706AF48F, 0xE963A535, 0x9E6495A3,
    0x0EDB8832, 0x79DCB8A4, 0xE0D5E91E, 0x97D2D988,
    0x09B64C2B, 0x7EB17CBD, 0xE7B82D07, 0x90BF1D91,
    0x1DB71064, 0x6AB020F2, 0xF3B97148, 0x84BE41DE,
    0x1ADAD47D, 0x6DDDE4EB, 0xF4D4B551, 0x83D385C7,
    0x136C9856, 0x646BA8C0, 0xFD62F97A, 0x8A65C9EC,
    0x14015C4F, 0x63066CD9, 0xFA0F3D63, 0x8D080DF5,
    0x3B6E20C8, 0x4C69105E, 0xD56041E4, 0xA2677172,
    0x3C03E4D1, 0x4B04D447, 0xD20D85FD, 0xA50AB56B,
    0x35B5A8FA, 0x42B2986C, 0xDBBBC9D6, 0xACBCF940,
    0x32D86CE3, 0x45DF5C75, 0xDCD60DCF, 0xABD13D59,
    0x26D930AC, 0x51DE003A, 0xC8D75180, 0xBFD06116,
    0x21B4F4B5, 0x56B3C423, 0xCFBA9599, 0xB8BDA50F,
    0x2802B89E, 0x5F058808, 0xC60CD9B2, 0xB10BE924,
    0x2F6F7C87, 0x58684C11, 0xC1611DAB, 0xB6662D3D,
    0x76DC4190, 0x01DB7106, 0x98D220BC, 0xEFD5102A,
    0x71B18589, 0x06B6B51F, 0x9FBFE4A5, 0xE8B8D433,
    0x7807C9A2, 0x0F00F934, 0x9609A88E, 0xE10E9818,
    0x7F6A0DBB, 0x086D3D2D, 0x91646C97, 0xE6635C01,
    0x6B6B51F4, 0x1C6C6162, 0x856530D8, 0xF262004E,
    0x6C0695ED, 0x1B01A57B, 0x8208F4C1, 0xF50FC457,
    0x65B0D9C6, 0x12B7E950, 0x8BBEB8EA, 0xFCB9887C,
    0x62DD1DDF, 0x15DA2D49, 0x8CD37CF3, 0xFBD44C65,
    0x4DB26158, 0x3AB551CE, 0xA3BC0074, 0xD4BB30E2,
    0x4ADFA541, 0x3DD895D7, 0xA4D1C46D, 0xD3D6F4FB,
    0x4369E96A, 0x346ED9FC, 0xAD678846, 0xDA60B8D0,
    0x44042D73, 0x33031DE5, 0xAA0A4C5F, 0xDD0D7CC9,
    0x5005713C, 0x270241AA, 0xBE0B1010, 0xC90C2086,
    0x5768B525, 0x206F85B3, 0xB966D409, 0xCE61E49F,
    0x5EDEF90E, 0x29D9C998, 0xB0D09822, 0xC7D7A8B4,
    0x59B33D17, 0x2EB40D81, 0xB7BD5C3B, 0xC0BA6CAD,
    0xEDB88320, 0x9ABFB3B6, 0x03B6E20C, 0x74B1D29A,
    0xEAD54739, 0x9DD277AF, 0x04DB2615, 0x73DC1683,
    0xE3630B12, 0x94643B84, 0x0D6D6A3E, 0x7A6A5AA8,
    0xE40ECF0B, 0x9309FF9D, 0x0A00AE27, 0x7D079EB1,
    0xF00F9344, 0x8708A3D2, 0x1E01F268, 0x6906C2FE,
    0xF762575D, 0x806567CB, 0x196C3671, 0x6E6B06E7,
    0xFED41B76, 0x89D32BE0, 0x10DA7A5A, 0x67DD4ACC,
    0xF9B9DF6F, 0x8EBEEFF9, 0x17B7BE43, 0x60B08ED5,
    0xD6D6A3E8, 0xA1D1937E, 0x38D8C2C4, 0x4FDFF252,
    0xD1BB67F1, 0xA6BC5767, 0x3FB506DD, 0x48B2364B,
    0xD80D2BDA, 0xAF0A1B4C, 0x36034AF6, 0x41047A60,
    0xDF60EFC3, 0xA867DF55, 0x316E8EEF, 0x4669BE79,
    0xCB61B38C, 0xBC66831A, 0x256FD2A0, 0x5268E236,
    0xCC0C7795, 0xBB0B4703, 0x220216B9, 0x5505262F,
    0xC5BA3BBE, 0xB2BD0B28, 0x2BB45A92, 0x5CB36A04,
    0xC2D7FFA7, 0xB5D0CF31, 0x2CD99E8B, 0x5BDEAE1D,
    0x9B64C2B0, 0xEC63F226, 0x756AA39C, 0x026D930A,
    0x9C0906A9, 0xEB0E363F, 0x72076785, 0x05005713,
    0x95BF4A82, 0xE2B87A14, 0x7BB12BAE, 0x0CB61B38,
    0x92D28E9B, 0xE5D5BE0D, 0x7CDCEFB7, 0x0BDBDF21,
    0x86D3D2D4, 0xF1D4E242, 0x68DDB3F8, 0x1FDA836E,
    0x81BE16CD, 0xF6B9265B, 0x6FB077E1, 0x18B74777,
    0x88085AE6, 0xFF0F6A70, 0x66063BCA, 0x11010B5C,
    0x8F659EFF, 0xF862AE69, 0x616BFFD3, 0x166CCF45,
    0xA00AE278, 0xD70DD2EE, 0x4E048354, 0x3903B3C2,
    0xA7672661, 0xD06016F7, 0x4969474D, 0x3E6E77DB,
    0xAED16A4A, 0xD9D65ADC, 0x40DF0B66, 0x37D83BF0,
    0xA9BCAE53, 0xDEBB9EC5, 0x47B2CF7F, 0x30B5FFE9,
    0xBDBDF21C, 0xCABAC28A, 0x53B39330, 0x24B4A3A6,
    0xBAD03605, 0xCDD70693, 0x54DE5729, 0x23D967BF,
    0xB3667A2E, 0xC4614AB8, 0x5D681B02, 0x2A6F2B94,
    0xB40BBE37, 0xC30C8EA1, 0x5A05DF1B, 0x2D02EF8D,
]


def crc32_calculate(data: bytes) -> int:
    crc = 0xFFFFFFFF
    for byte in data:
        crc = CRC32_TABLE[(crc ^ byte) & 0xFF] ^ (crc >> 8)
    return crc ^ 0xFFFFFFFF


# ========== 固件头操作 ==========


def build_firmware_header(
    version: Tuple[int, int, int],
    data: bytes,
    target_addr: int,
    timestamp: int,
) -> bytes:
    """
    构建 64 字节固件头。

    结构 (packed):
      - magic:       4B 魔数 "FWMR" (0x46574D52)
      - version:     4B 版本号 (major<<24 | minor<<16 | patch)
      - crc32:       4B 固件数据 CRC32
      - firmware_size: 4B 固件数据长度
      - target_addr: 4B 目标地址
      - timestamp:   4B 编译时间戳
      - commit_hash: 8B Git commit hash (可选)
      - reserved:   32B 保留 (0xFF)
    """
    major, minor, patch = version
    ver = (major << 24) | (minor << 16) | patch

    fw_crc = crc32_calculate(data)

    header = struct.pack(
        '<III III 8s 32s',
        FW_HEADER_MAGIC,
        ver,
        fw_crc,
        len(data),
        target_addr,
        timestamp,
        b'\x00' * 8,        # commit_hash
        b'\xFF' * 32,        # reserved
    )
    return header


def parse_firmware_header(data: bytes) -> Optional[dict]:
    """解析固件头，返回字典或 None"""
    if len(data) < FW_HEADER_SIZE:
        return None

    try:
        magic, version, crc, fw_size, target_addr, ts = struct.unpack(
            '<III III', data[:24]
        )
    except struct.error:
        return None

    if magic != FW_HEADER_MAGIC:
        return None

    major = (version >> 24) & 0xFF
    minor = (version >> 16) & 0xFF
    patch = version & 0xFFFF

    return {
        'magic': hex(magic),
        'version': f'{major}.{minor}.{patch}',
        'crc32': hex(crc),
        'size': fw_size,
        'target_addr': hex(target_addr),
        'timestamp': ts,
        'time_str': time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(ts)),
    }


# ========== 串口通信 ==========


class BootloaderSerial:
    """与 STM32 Bootloader 串口通信"""

    def __init__(self, port: str, baud: int = 115200, timeout: float = 5.0):
        self.ser = serial.Serial(
            port=port,
            baudrate=baud,
            bytesize=serial.EIGHTBITS,
            parity=serial.PARITY_NONE,
            stopbits=serial.STOPBITS_ONE,
            timeout=timeout,
        )
        self.tx_count = 0

    def close(self):
        if self.ser and self.ser.is_open:
            self.ser.close()

    def _calculate_frame_crc(self, frame: bytes) -> int:
        """计算帧 CRC (从 CMD 字段开始)"""
        # frame: sync0(1) sync1(1) cmd(1) len(2) data(n) crc(4)
        # CRC 计算范围: cmd + len + data
        return crc32_calculate(frame[2:-4])

    def send_frame(self, cmd: int, data: bytes = b'') -> None:
        """发送一帧"""
        length = len(data)
        frame = bytearray(4 + length + 4)
        frame[0] = FRAME_SYNC0
        frame[1] = FRAME_SYNC1
        frame[2] = cmd
        frame[3] = length & 0xFF
        frame[4] = (length >> 8) & 0xFF
        if data:
            frame[5:5 + length] = data
        # CRC: 从 cmd 开始到数据结束
        crc = crc32_calculate(bytes(frame[2:5 + length]))
        frame[5 + length:] = struct.pack('<I', crc)

        self.ser.write(bytes(frame))
        self.tx_count += 1

    def read_response(self, timeout: Optional[float] = None) -> Optional[dict]:
        """读取一帧响应"""
        old_timeout = self.ser.timeout
        if timeout is not None:
            self.ser.timeout = timeout

        try:
            # 等待 sync0
            sync0 = self.ser.read(1)
            if not sync0 or sync0[0] != FRAME_SYNC0:
                return None

            # 读取剩余帧
            rest = self.ser.read(7)  # sync1(1) + cmd(1) + status(1) + len(2) + crc(4)
            if len(rest) < 7:
                return None

            if rest[0] != FRAME_SYNC1:
                return None

            cmd = rest[1]
            status = rest[2]
            data_len = rest[3] | (rest[4] << 8)

            # 读数据 + CRC
            remaining = data_len + 4
            payload = self.ser.read(remaining)
            if len(payload) < remaining:
                return None

            data = payload[:data_len] if data_len > 0 else b''
            recv_crc = struct.unpack('<I', payload[data_len:])[0]

            # 验证 CRC
            calc_crc = crc32_calculate(bytes([cmd, status, rest[3], rest[4]]) + data)

            return {
                'cmd': cmd,
                'status': status,
                'data': data,
                'crc_ok': calc_crc == recv_crc,
            }
        finally:
            self.ser.timeout = old_timeout

    def wait_for_bootloader(self, timeout: float = 3.0) -> bool:
        """等待 Bootloader 启动完成并响应 CMD_GET_INFO"""
        # 发送获取信息命令
        for _ in range(3):
            self.send_frame(CMD_GET_INFO)
            resp = self.read_response(timeout=1.0)
            if resp and resp['status'] == RESP_OK:
                return True
        return False

    def get_info(self) -> Optional[dict]:
        """获取 Bootloader 信息"""
        self.send_frame(CMD_GET_INFO)
        resp = self.read_response()
        if resp and resp['status'] == RESP_OK and len(resp['data']) >= 6:
            return {
                'version': f"{resp['data'][0]}.{resp['data'][1]}.{resp['data'][2]}",
                'bl_size_kb': resp['data'][3],
                'app_a_valid': bool(resp['data'][4]),
                'app_b_valid': bool(resp['data'][5]),
            }
        return None

    def erase_app(self, addr: int) -> bool:
        """擦除 APP 区"""
        data = struct.pack('<I', addr)
        self.send_frame(CMD_ERASE_FLASH, data)
        resp = self.read_response(timeout=10.0)
        return resp is not None and resp['status'] == RESP_OK

    def write_chunk(self, offset: int, chunk: bytes) -> bool:
        """写入一块数据"""
        data = struct.pack('<I', offset) + chunk
        self.send_frame(CMD_WRITE_DATA, data)
        resp = self.read_response()
        return resp is not None and resp['status'] == RESP_OK

    def verify_and_program(self) -> bool:
        """触发校验和编程"""
        self.send_frame(CMD_VERIFY)
        resp = self.read_response(timeout=15.0)
        return resp is not None and resp['status'] == RESP_OK

    def jump_to_app(self, addr: int = APP_A_ADDR) -> bool:
        """跳转到 APP"""
        data = struct.pack('<I', addr)
        self.send_frame(CMD_JUMP_TO_APP, data)
        resp = self.read_response(timeout=1.0)
        return resp is not None and resp['status'] == RESP_OK

    def get_version(self) -> Optional[str]:
        """获取 Bootloader 版本"""
        self.send_frame(CMD_GET_VERSION)
        resp = self.read_response()
        if resp and resp['status'] == RESP_OK and len(resp['data']) >= 4:
            v = struct.unpack('<I', resp['data'][:4])[0]
            major = (v >> 24) & 0xFF
            minor = (v >> 16) & 0xFF
            patch = v & 0xFFFF
            return f'{major}.{minor}.{patch}'
        return None


# ========== 主流程 ==========


def upload_firmware(
    port: str,
    firmware_data: bytes,
    key: bytes = DEFAULT_AES_KEY,
    encrypt: bool = False,
    verify: bool = True,
    chunk_size: int = 256,
    timeout: float = 5.0,
) -> bool:
    """上传固件到 Bootloader"""

    loader = BootloaderSerial(port, timeout=timeout)

    try:
        # 1. 等待 Bootloader
        print("等待 Bootloader 连接...")
        if not loader.wait_for_bootloader(timeout=timeout):
            print("错误: Bootloader 未响应")
            return False

        info = loader.get_info()
        if info:
            print(f"  Bootloader 版本: {info['version']}")
            print(f"  App A: {'有效' if info['app_a_valid'] else '无效'}")
            print(f"  App B: {'有效' if info['app_b_valid'] else '无效'}")
        else:
            print("  Bootloader 已连接 (信息获取失败)")

        # 2. 加密（如果需要）
        fw_to_send = firmware_data
        if encrypt:
            print("正在加密固件 (AES-128 ECB)...")
            cipher = AES.new(key, AES.MODE_ECB)
            fw_to_send = cipher.encrypt(pad(firmware_data, AES.block_size))
            print(f"  加密后大小: {len(fw_to_send)} 字节")

        # 3. 擦除 Flash
        print("正在擦除目标 Flash...")
        if not loader.erase_app(APP_A_ADDR):
            print("错误: Flash 擦除失败")
            return False
        print("  擦除完成")

        # 4. 分块写入
        print(f"正在写入固件 ({len(fw_to_send)} 字节)...")
        total_chunks = (len(fw_to_send) + chunk_size - 1) // chunk_size

        with tqdm(total=total_chunks, unit='chunk', desc='发送中') as pbar:
            for offset in range(0, len(fw_to_send), chunk_size):
                chunk = fw_to_send[offset:offset + chunk_size]
                if not loader.write_chunk(offset, chunk):
                    print(f"\n错误: 写入失败 @ offset 0x{offset:X}")
                    return False
                pbar.update(1)

        print("  写入完成")

        # 5. 校验和编程
        if verify:
            print("正在校验...")
            if not loader.verify_and_program():
                print("错误: 校验失败 (CRC 不匹配或固件头无效)")
                return False
            print("  校验通过!")

        # 6. 跳转到 APP
        print("正在跳转到 APP...")
        loader.jump_to_app(APP_A_ADDR)
        print("跳转命令已发送")

        return True

    finally:
        loader.close()


def main():
    parser = argparse.ArgumentParser(
        description='STM32 IAP Bootloader 固件发送工具',
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
示例:
  %(prog)s --port COM3 --file app.bin
  %(prog)s --port COM3 --file app.bin --encrypt --version 1.0.1
  %(prog)s --info-only --file firmware.bin
  %(prog)s --port /dev/ttyUSB0 --file app.bin --encrypt --key 0123456789ABCDEF0123456789ABCDEF
        """,
    )

    parser.add_argument('--port', '-p', default='COM3',
                        help='串口号 (默认: COM3)')
    parser.add_argument('--file', '-f', required=True,
                        help='固件 .bin 文件路径')
    parser.add_argument('--baud', '-b', type=int, default=115200,
                        help='波特率 (默认: 115200)')
    parser.add_argument('--encrypt', '-e', action='store_true',
                        help='加密固件')
    parser.add_argument('--key', '-k', default=None,
                        help='AES-128 密钥 (32 位 HEX，16 字节)')
    parser.add_argument('--addr', '-a', default=None,
                        help='目标写入地址 (HEX，默认 0x08008000)')
    parser.add_argument('--version', '-v', default='1.0.0',
                        help='固件版本号 (默认: 1.0.0)')
    parser.add_argument('--info-only', '-i', action='store_true',
                        help='仅显示固件信息，不发送')
    parser.add_argument('--no-verify', action='store_true',
                        help='发送后不校验')
    parser.add_argument('--timeout', '-t', type=int, default=5,
                        help='串口超时秒数 (默认: 5)')

    args = parser.parse_args()

    # 检查文件是否存在
    if not os.path.isfile(args.file):
        print(f"错误: 文件不存在: {args.file}")
        sys.exit(1)

    # 读取固件
    with open(args.file, 'rb') as f:
        raw_firmware = f.read()

    print(f"固件文件: {args.file}")
    print(f"原始大小: {len(raw_firmware)} 字节")

    # 解析版本号
    try:
        parts = args.version.split('.')
        ver_tuple = (int(parts[0]), int(parts[1]), int(parts[2]))
    except (IndexError, ValueError):
        print("错误: 版本号格式无效，期望 X.Y.Z")
        sys.exit(1)

    # 目标地址
    target_addr = APP_A_ADDR
    if args.addr:
        try:
            target_addr = int(args.addr, 16)
            if target_addr not in (APP_A_ADDR, APP_B_ADDR):
                print(f"警告: 目标地址 {hex(target_addr)} 不在预期范围")
        except ValueError:
            print(f"错误: 无效地址格式: {args.addr}")
            sys.exit(1)

    # 密钥
    aes_key = DEFAULT_AES_KEY
    if args.key:
        try:
            key_bytes = bytes.fromhex(args.key)
            if len(key_bytes) != 16:
                print("错误: AES 密钥必须为 16 字节 (32 HEX 字符)")
                sys.exit(1)
            aes_key = key_bytes
        except ValueError:
            print("错误: 密钥格式无效，需要 HEX 字符串")
            sys.exit(1)

    # 构建固件头 + 数据
    timestamp = int(time.time())
    header = build_firmware_header(ver_tuple, raw_firmware, target_addr, timestamp)
    fw_with_header = header + raw_firmware

    print(f"固件版本: {args.version}")
    print(f"目标地址: {hex(target_addr)}")
    print(f"带头大小: {len(fw_with_header)} 字节")
    print(f"CRC32: {hex(crc32_calculate(raw_firmware))}")

    # 信息预览
    info = parse_firmware_header(header)
    if info:
        print(f"\n固件头信息:")
        print(f"  魔数:    {info['magic']}")
        print(f"  版本:    {info['version']}")
        print(f"  CRC32:  {info['crc32']}")
        print(f"  大小:    {info['size']} 字节")
        print(f"  目标:    {info['target_addr']}")
        print(f"  时间戳:  {info['time_str']}")

    # 仅显示信息
    if args.info_only:
        return

    # 上传
    print(f"\n开始上传固件到 {args.port}...")
    success = upload_firmware(
        port=args.port,
        firmware_data=fw_with_header,
        key=aes_key,
        encrypt=args.encrypt,
        verify=not args.no_verify,
        timeout=args.timeout,
    )

    if success:
        print("\n固件升级成功!")
    else:
        print("\n固件升级失败!")
        sys.exit(1)


if __name__ == '__main__':
    main()

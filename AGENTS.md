# 开发任务
1. 工程结构
保留原有 V0.1 的文本协议模块，新建二进制协议模块。
common/
├── ring_buffer.c
├── ring_buffer.h
├── protocol.c        # 原有文本协议
├── protocol.h
├── frame.c           # 新增
└── frame.h           # 新增

tests/
├── uart_test.c
└── frame_encode_test.c
2. 接口定义
本次你需要实现两个函数。
uint16_t crc16_ccitt(const uint8_t *data,
                     size_t len);
int frame_encode(uint8_t type,
                 uint16_t seq,
                 const uint8_t *payload,
                 size_t len,
                 uint8_t *out,
                 size_t cap);
参数说明：
参数	含义
type	消息类型
seq	消息序列号
payload	有效载荷指针
len	有效载荷长度
out	编码后的输出缓冲区
cap	输出缓冲区容量
返回值	成功返回完整帧长度，失败返回负数
开发约束
- 不使用动态内存。
- 不依赖 Linux 或 STM32 平台接口。
- 支持零长度载荷，此时允许 payload == NULL。
- 支持最大 256 字节载荷。
- 支持任意二进制数据。
- 输出缓冲区容量不足时返回错误。
- 参数检查失败时不得修改输出缓冲区。
- CRC 覆盖 VER 到 PAYLOAD 的全部字节，不包含 SOF 和 CRC 本身。

# 协议帧格式设计
本项目暂定以下协议格式。
                         DEMS Protocol
┌────────┬────────┬────────┬────────┬────────┬──────────┬────────┐
│  SOF   │  VER   │  TYPE  │  SEQ   │  LEN   │ PAYLOAD  │ CRC16  │
├────────┼────────┼────────┼────────┼────────┼──────────┼────────┤
│   2B   │   1B   │   1B   │   2B   │   2B   │ 0~256B   │   2B   │
└────────┴────────┴────────┴────────┴────────┴──────────┴────────┘
         │                                              │
         └──────────── CRC 校验覆盖范围 ─────────────────┘
字段	偏移量	长度	含义	本项目约定
SOF	0	2B	帧起始标志	0xA55A
VER	2	1B	协议版本	0x01
TYPE	3	1B	消息类型	见下表
SEQ	4	2B	消息序列号	0～65535
LEN	6	2B	有效载荷长度	0～256
PAYLOAD	8	可变	业务数据	任意二进制数据
CRC16	8 + LEN	2B	数据校验	CRC-16/CCITT-FALSE
最短帧长度为 10 字节，最长帧长度为 266 字节。

所有多字节字段统一使用大端字节序（Big Endian）。